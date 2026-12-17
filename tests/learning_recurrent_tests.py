"""Real recurrent rollouts, raw integer inputs, sequence export and isolation."""

import tempfile
from pathlib import Path

import gymnasium as gym
import numpy as np
import torch
from gymnasium import spaces
from sb3_contrib import RecurrentPPO

from demi_learning.backend import GraphFeatures
from demi_learning.recurrent import create_recurrent_model, export_recurrent, ExportRecurrentPolicy


class MemoryProbe(gym.Env):
    observation_space = spaces.Dict({"identifier": spaces.Box(0, 2 ** 24 + 1, (1,), np.int64)})
    action_space = spaces.Discrete(2)

    def reset(self, *, seed=None, options=None):
        super().reset(seed=seed)
        self.steps = 0
        return {"identifier": np.array([2 ** 24 + 1], np.int64)}, {}

    def step(self, action):
        self.steps += 1
        return {"identifier": np.array([2 ** 24 + 1], np.int64)}, 0.0, False, self.steps == 4, {}


def main():
    torch.set_num_threads(1)
    config = {"model": {"format_version": 1,
        "inputs": [{"name": "identifier", "dtype": "int64", "shape": [1]}],
        "nodes": [{"id": "center", "op": "scale", "inputs": ["identifier"],
                   "params": {"factor": 1, "offset": -(2 ** 24)}},
                  {"id": "features", "op": "float", "inputs": ["center"]}],
        "outputs": {"features": "features"}},
        "algorithm": {"name": "RecurrentPPO", "n_steps": 8, "batch_size": 4, "n_epochs": 1},
        "policy": {"recurrent": {"n_lstm_layers": 2, "lstm_hidden_size": 8}}}
    env = MemoryProbe()
    model = create_recurrent_model(env, config, "cpu", 7, GraphFeatures)
    captured = []
    hook = model.policy.features_extractor.graph.register_forward_pre_hook(
        lambda module, args: captured.append(args[0]["identifier"].clone()))
    observation, _ = env.reset()
    state = None
    for tick in range(4):
        _, state = model.predict(observation, state=state, episode_start=np.array([tick == 0]))
    model.learn(8)
    hook.remove()
    assert captured
    assert all(value.dtype == torch.int64 and torch.all((value == 2 ** 24 + 1) | (value == 0)) for value in captured)
    module = ExportRecurrentPolicy(model.policy).eval()
    observations = torch.tensor([[2 ** 24 + 1], [2 ** 24]], dtype=torch.int64)
    hidden = torch.randn(2, 2, 8)
    cell = torch.randn(2, 2, 8)
    with torch.no_grad():
        batched = module(observations, hidden, cell, torch.tensor([False, True]))
        for index in range(2):
            single = module(observations[index:index + 1], hidden[:, index:index + 1],
                            cell[:, index:index + 1], torch.tensor([index == 1]))
            torch.testing.assert_close(batched[0][index:index + 1], single[0])
            torch.testing.assert_close(batched[1][:, index:index + 1], single[1])
        reset = module(observations, hidden, cell, torch.ones(2, dtype=torch.bool))
        clean = module(observations, torch.zeros_like(hidden), torch.zeros_like(cell), torch.zeros(2, dtype=torch.bool))
        for actual, expected in zip(reset, clean):
            torch.testing.assert_close(actual, expected)
    with tempfile.TemporaryDirectory() as directory:
        output = Path(directory)
        model.save(output / "checkpoint")
        restored = RecurrentPPO.load(output / "checkpoint", env=env)
        original_action, original_state = model.predict(observation, state=state, episode_start=np.array([False]), deterministic=True)
        restored_action, restored_state = restored.predict(observation, state=state, episode_start=np.array([False]), deterministic=True)
        np.testing.assert_array_equal(original_action, restored_action)
        for actual, expected in zip(restored_state, original_state):
            np.testing.assert_allclose(actual, expected, rtol=1e-4, atol=1e-5)
        restored.learn(8, reset_num_timesteps=False)
        assert restored.num_timesteps == 16
        export_recurrent(restored, output, config)
    print("Recurrent PPO rollouts, checkpoint resume, raw dtype, sequence ONNX parity and NPC isolation passed")


if __name__ == "__main__":
    main()
