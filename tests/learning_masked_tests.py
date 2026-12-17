"""Actual library masked rollouts, raw integer preservation and ONNX masks."""

import tempfile
import json
import copy
from pathlib import Path
from unittest.mock import patch

import gymnasium as gym
import numpy as np
import torch
from gymnasium import spaces
from sb3_contrib import MaskablePPO

from demi_learning import backend
from demi_learning.backend import create_model
from demi_learning.identity_audit import TrainingIdentities
from demi_learning.demonstrations import demonstrations
from demi_learning.environment import DemiEnv
from demi_learning.masked import validate_mask, export_masked
from demi_learning.initialization import read_initialization


class Probe(gym.Env):
    observation_space = spaces.Dict({"identifier": spaces.Box(0, 2 ** 24 + 1, (1,), np.int64)})
    action_space = spaces.Discrete(3)

    def reset(self, *, seed=None, options=None):
        super().reset(seed=seed)
        self.steps = 0
        return {"identifier": np.array([2 ** 24 + 1], np.int64)}, {"expert_action": 1, "layout_id": "probe"}

    def action_masks(self):
        return np.array([False, True, False])

    def step(self, action):
        assert action == 1
        self.steps += 1
        return {"identifier": np.array([2 ** 24 + 1], np.int64)}, 1.0, False, self.steps == 4, {"expert_action": 1, "layout_id": "probe"}


def main():
    torch.set_num_threads(1)
    for invalid in ([0, 1, 0], [False, False, False], [True], [[True, False, False]]):
        try:
            validate_mask(invalid, 3)
            raise AssertionError("Invalid action mask accepted")
        except ValueError:
            pass
    native = DemiEnv.__new__(DemiEnv)
    native.action_space = spaces.Discrete(3)
    native._last_info = {"action_mask": [False, True, False]}
    np.testing.assert_array_equal(native.action_masks(), [False, True, False])
    native._last_info = {}
    try:
        native.action_masks()
        raise AssertionError("Missing mask accepted")
    except ValueError:
        pass
    config = {"model": {"format_version": 1,
        "inputs": [{"name": "identifier", "dtype": "int64", "shape": [1]}],
        "nodes": [{"id": "center", "op": "scale", "inputs": ["identifier"],
                   "params": {"factor": 1, "offset": -(2 ** 24)}},
                  {"id": "features", "op": "float", "inputs": ["center"]}],
        "outputs": {"features": "features"}},
        "algorithm": {"name": "MaskablePPO", "n_steps": 8, "batch_size": 4, "n_epochs": 1}}
    env = TrainingIdentities(Probe(), "layout_id")
    model = create_model(env, config, "cpu", 7)
    captured = []
    hook = model.policy.features_extractor.graph.register_forward_pre_hook(
        lambda module, args: captured.append(args[0]["identifier"].clone()))
    observation, _ = env.reset()
    for _ in range(10):
        action, _ = model.predict(observation, action_masks=env.get_wrapper_attr("action_masks")(), deterministic=False)
        assert action == 1
    demonstrations(model, env, {"rounds": [{"steps": 4, "epochs": 1, "policy_probability": 1}]}, 7)
    model.learn(8)
    with patch.object(backend, "environment", side_effect=lambda *args, **kwargs: (Probe(), config)):
        evaluation = backend.evaluate(model, "project", "task", [7, 8])
    assert evaluation["results"]["trained"]["action_masking"]
    assert evaluation["results"]["random"]["mean_return"] == 4
    hook.remove()
    assert captured and all(value.dtype == torch.int64 and torch.all(value == 2 ** 24 + 1) for value in captured)
    with tempfile.TemporaryDirectory() as directory:
        output = Path(directory)
        model.save(output / "checkpoint")
        restored = MaskablePPO.load(output / "checkpoint", env=env)
        restored.learn(8, reset_num_timesteps=False)
        assert restored.num_timesteps == 16
        path = export_masked(restored, output, config)
        import onnxruntime as ort
        session = ort.InferenceSession(str(path))
        logits = session.run(None, {"identifier": np.full((3, 1), 2 ** 24 + 1, np.int64),
                                  "action_mask": np.array([[False, True, False]] * 3)})[0]
        assert np.all(np.argmax(logits, axis=1) == 1)
        assert np.all(logits[:, [0, 2]] == -1e8)
    class UnmaskedProbe(Probe):
        def step(self, action):
            self.steps += 1
            return {"identifier": np.array([2 ** 24 + 1], np.int64)}, float(action == 1), False, self.steps == 4, {}

    with tempfile.TemporaryDirectory() as directory:
        output = Path(directory)
        source_configuration = copy.deepcopy(config)
        source_configuration["format_version"] = 1
        source_configuration["algorithm"]["name"] = "PPO"
        source_env = TrainingIdentities(UnmaskedProbe(), "layout_id")
        source = create_model(source_env, source_configuration, "cpu", 11)
        source.learn(8)
        assert source.policy.optimizer.state_dict()["state"]
        source.save(output / "ppo.zip")
        (output / "learning.json").write_text(json.dumps(source_configuration))
        source_env.save(output / "training-identities.json")
        original_audit = (output / "training-identities.json").read_text()
        parameters, identities, provenance = read_initialization(output, config, "cpu", "layout_id")
        initialized = create_model(Probe(), config, "cpu", 12)
        initialized.policy.load_state_dict(parameters, strict=True)
        assert initialized.num_timesteps == 0
        assert initialized.policy.optimizer.state_dict()["state"] == {}
        for key, tensor in source.policy.state_dict().items():
            torch.testing.assert_close(initialized.policy.state_dict()[key], tensor, rtol=0, atol=0)
        assert identities == source_env.records
        assert provenance["algorithm"] == "PPO"
        assert not provenance["optimizer_restored"] and not provenance["counters_restored"]
        initialized_env = TrainingIdentities(Probe(), "layout_id", identities)
        initialized_env.reset(seed=13)
        assert initialized_env.records["probe"]["episodes"] == source_env.records["probe"]["episodes"] + 1
        assert (output / "training-identities.json").read_text() == original_audit
        incompatible = copy.deepcopy(config)
        incompatible["policy"] = {"actor": [17]}
        try:
            read_initialization(output, incompatible, "cpu", "layout_id")
            raise AssertionError("Incompatible initialization accepted")
        except ValueError as error:
            assert "policy architecture" in str(error)
    print("MaskablePPO learning, resume, masks, raw integer dtype and dynamic ONNX parity passed")


if __name__ == "__main__":
    main()
