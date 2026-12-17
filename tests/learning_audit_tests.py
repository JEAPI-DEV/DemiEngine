"""Evaluation context, identity disjointness and demonstration snapshot probes."""

import copy
import tempfile
from pathlib import Path
from unittest.mock import patch

import gymnasium as gym
import numpy as np
import torch
from gymnasium import spaces

from demi_learning import backend
from demi_learning.demonstrations import demonstrations, demonstration_rounds
from demi_learning.identity_audit import TrainingIdentities, load_training_identities
from demi_learning.evaluation_diagnostics import episode_record, aggregate_diagnostics


CONFIG = {"format_version": 1, "algorithm": {"name": "PPO"},
          "environment": {"max_steps": 2, "context": {"supervision": True, "base": 7}},
          "evaluation": {"context": {"heldout": True, "supervision": False}, "disjoint_info_key": "layout_id", "diagnostics_info_key": "feedback"}}


class Probe(gym.Env):
    observation_space = spaces.Dict({"pixels": spaces.Box(0, 255, (2, 2, 3), np.uint8)})
    action_space = spaces.Discrete(2)

    def __init__(self, project=None, task=None, **options):
        self.descriptor = {"learning": copy.deepcopy(CONFIG)}
        self.context = options.get("context", {})
        self.buffer = np.empty((2, 2, 3), np.uint8)

    def reset(self, *, seed=None, options=None):
        super().reset(seed=seed)
        self.steps = 0
        self.buffer.fill(seed % 256)
        self.layout = ("heldout" if self.context.get("heldout") else "train") + str(seed)
        return {"pixels": self.buffer}, {"layout_id": self.layout, "expert_action": 1}

    def step(self, action):
        self.steps += 1
        self.buffer.fill(255)
        return {"pixels": self.buffer}, float(action == 1), False, self.steps == 2, {"success": action == 1, "expert_action": 1, "feedback": {"ticks": self.steps, "reward_total": self.steps * 0.5}}


class Policy:
    def predict(self, observation, **kwargs):
        assert set(observation) == {"pixels"}
        return 1, None


def main():
    torch.set_num_threads(1)
    with patch.object(backend, "DemiEnv", Probe):
        env, config = backend.environment("project", "task", evaluation=True)
        assert env.context == {"base": 7, "supervision": False, "heldout": True}
        assert config["environment"]["context"]["supervision"] is True
        report = backend.evaluate(Policy(), "project", "task", [10, 11], {"train10": {}})
        audit = report["identity_audit"]
        assert audit["passed"] and audit["evaluation_identities"] == ["heldout10", "heldout11"]
        assert report["results"]["trained"]["success_rate"] == 1
        assert report["results"]["trained"]["diagnostics"]["feedback_totals"]["ticks"] == 4
        assert report["results"]["trained"]["diagnostics"]["feedback_means"]["ticks"] == 2
        assert report["results"]["trained"]["episode_records"][0]["initial_identity"] == "heldout10"
        # Independent recreation/replay yields identical layouts and metrics.
        assert report == backend.evaluate(Policy(), "project", "task", [10, 11], {"train10": {}})
        overlap = backend.evaluate(Policy(), "project", "task", [10], {"heldout10": {}})
        assert overlap["identity_audit"]["training_overlap"] == ["heldout10"]
        assert not overlap["identity_audit"]["passed"]
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "training-identities.json"
        try:
            load_training_identities(path, "layout_id")
            raise AssertionError("Missing audit accepted")
        except ValueError:
            pass
        env = TrainingIdentities(Probe(), "layout_id")
        env.reset(seed=10)
        env.save(path)
        resumed = TrainingIdentities(Probe(), "layout_id", load_training_identities(path, "layout_id"))
        resumed.reset(seed=10)
        resumed.reset(seed=11)
        assert resumed.records["train10"]["episodes"] == 2
        assert set(resumed.records) == {"train10", "train11"}
    graph = {"format_version": 1, "inputs": [{"name": "pixels", "dtype": "uint8", "shape": [2, 2, 3]}],
        "nodes": [{"id": "float", "op": "float", "inputs": ["pixels"]},
                  {"id": "flat", "module": "Flatten", "inputs": ["float"]}], "outputs": {"features": "flat"}}
    model = backend.create_model(Probe(), {"model": graph, "algorithm": {"name": "PPO", "n_steps": 4, "batch_size": 2}}, "cpu", 7)
    captured = []
    hook = model.policy.features_extractor.graph.register_forward_pre_hook(
        lambda module, args: captured.append(args[0]["pixels"].detach().clone()))
    rate = model.policy.optimizer.param_groups[0]["lr"]
    demonstrations(model, Probe(), {"steps": 4, "batch_size": 4, "epochs": 1, "learning_rate": 0.01}, 7)
    hook.remove()
    values = captured[0]
    assert values.dtype == torch.uint8 and values.shape == (4, 2, 2, 3)
    assert sorted(values[:, 0, 0, 0].tolist()) == [7, 9, 255, 255]
    assert model.policy.optimizer.param_groups[0]["lr"] == rate
    modes = {"rounds": [{"when": "fresh", "steps": 2, "epochs": 0},
                         {"when": "resume", "steps": 4, "epochs": 0}]}
    assert demonstrations(model, Probe(), modes, 7)["samples"] == 2
    assert demonstrations(model, Probe(), modes, 7, resuming=True)["samples"] == 4
    with patch.object(model.policy, "get_distribution", side_effect=RuntimeError("probe")):
        try:
            demonstrations(model, Probe(), {"steps": 2, "learning_rate": 0.02}, 7)
        except RuntimeError:
            pass
    assert model.policy.optimizer.param_groups[0]["lr"] == rate
    executed = []
    targets_seen = []
    snapshots = []
    recovery_env = Probe()
    original_step = recovery_env.step
    original_distribution = model.policy.get_distribution

    def record_step(action):
        executed.append(action)
        return original_step(action)

    def record_distribution(observations):
        snapshots.extend(observations["pixels"][:, 0, 0, 0].cpu().tolist())
        distribution = original_distribution(observations)
        class RecordedDistribution:
            def get_actions(self, **kwargs):
                return distribution.get_actions(**kwargs)

            def log_prob(self, targets):
                targets_seen.extend(targets.cpu().tolist())
                return distribution.log_prob(targets)

        return RecordedDistribution()

    rounds = {"steps": 999, "batch_size": 8, "rounds": [
        {"steps": 2, "epochs": 0},
        {"steps": 2, "policy_probability": 1, "epochs": 1},
        {"steps": 2, "policy_probability": 1, "epochs": 1}]}
    with patch.object(recovery_env, "step", side_effect=record_step), \
         patch.object(model, "predict", return_value=(np.array(0), None)) as predict, \
         patch.object(model.policy, "get_distribution", side_effect=record_distribution):
        summary = demonstrations(model, recovery_env, rounds, 7)
    assert summary["samples"] == 6
    assert summary["rounds"][0]["learner_actions"] == 0
    assert summary["rounds"][1]["learner_expert_disagreements"] == 2
    assert summary["rounds"][1]["correction_pairs"] == [{"learner_action": 0, "expert_action": 1, "count": 2}]
    assert summary["rounds"][1]["epochs"][0]["samples"] == 4
    assert 0 <= summary["rounds"][1]["epochs"][0]["accuracy"] <= 1
    assert executed == [1, 1, 0, 0, 0, 0]
    assert predict.call_count == 4
    assert all(set(call.args[0]) == {"pixels"} for call in predict.call_args_list)
    assert targets_seen == [1] * 10  # Four aggregated samples, then six.
    assert sorted(snapshots) == [7, 7, 9, 9, 11, 255, 255, 255, 255, 255]
    assert model.policy.optimizer.param_groups[0]["lr"] == rate
    with patch.object(model.policy, "lstm_actor", object(), create=True):
        try:
            demonstrations(model, Probe(), rounds, 7)
            raise AssertionError("Recurrent shuffled recovery rounds accepted")
        except ValueError as error:
            assert "sequence training" in str(error)
    assert demonstration_rounds({"rounds": []}) == []
    for invalid in ({"steps": 2, "policy_probability": 2}, {"steps": 2, "epochs": -1}):
        try:
            demonstration_rounds({"rounds": [invalid]})
            raise AssertionError("Invalid recovery round accepted")
        except ValueError:
            pass
    timeout = episode_record(3, {"feedback": {"ticks": 4}}, success=False, steps=4,
        total_return=-1, truncated=True, diagnostics_key="feedback")
    assert timeout["failure_reason"] == "timeout"
    assert aggregate_diagnostics([timeout])["failure_reasons"] == {"timeout": 1}
    for invalid in ({"nested": {}}, {"not_numeric": "opaque"}, {"infinite": float("inf")}):
        try:
            episode_record(3, {"feedback": invalid}, success=False, steps=4,
                total_return=-1, truncated=True, diagnostics_key="feedback")
            raise AssertionError("Opaque feedback accepted")
        except ValueError as error:
            assert "finite number" in str(error)
    print("Evaluation contexts, identity audits, diagnostics, recovery reports and raw snapshots passed")


if __name__ == "__main__":
    main()
