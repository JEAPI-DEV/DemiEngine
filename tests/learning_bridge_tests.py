"""Real native-world Gymnasium checks; no Python simulation or neural math."""

from functools import partial
from pathlib import Path
import sys
import tempfile

import gymnasium as gym
import numpy as np

from demi_learning import DemiEnv


PROJECT = Path(__file__).parent / "fixtures/learning_episode/demi.project.json"
TASK = "script://scripts/task.lua"


def rejects(work):
    try:
        work()
    except (ValueError, RuntimeError, TypeError):
        return
    raise AssertionError("Invalid episode operation was accepted")


def main():
    with tempfile.TemporaryDirectory(prefix="demi-gym-tests-") as storage:
        env = DemiEnv(PROJECT, TASK, context={"testing": True}, storage_root=storage,
                      ticks_per_action=2, max_steps=10)
        try:
            first, info = env.reset(seed=42)
            assert first["state"].dtype == np.float32
            assert env.observation_space.contains(first)
            assert info["startup_state"] == "42" and not info["dirty_storage"]
            rejects(lambda: env.step(3))
            one, reward, terminated, truncated, info = env.step(2)
            assert reward == 2 and not terminated and not truncated
            assert info["_demi"]["fixed_tick"] == 2 and one["state"][2] > 0
            two, reward, terminated, truncated, _ = env.step(2)
            assert reward == 2 and terminated and not truncated
            rejects(lambda: env.step(2))
            reset, other = env.reset(seed=42)
            np.testing.assert_array_equal(first["state"], reset["state"])
            np.testing.assert_array_equal(one["state"], env.step(2)[0]["state"])
            assert not other["dirty_storage"]
            changed, info = env.reset(seed=43)
            assert info["startup_state"] == "43"
            rejects(lambda: env.reset(seed=1, options={"bad_reward": True}))
            rejects(lambda: env.step(1))
            env.reset(seed=42)
        finally:
            env.close()
        assert not list(Path(storage).iterdir())
        rejects(lambda: env.step(1))
        rejects(lambda: env.reset(seed=42))

        with DemiEnv(PROJECT, TASK, context={"testing": True}, max_steps=1) as env:
            env.reset(seed=3, options={"limit": 2})
            _, _, terminated, truncated, _ = env.step(1)
            assert not terminated and truncated

        # Discovery reads the contract without attempting an RGB observation.
        with DemiEnv(PROJECT, TASK, context={"testing": True, "rgb": True}) as env:
            assert env.observation_space["rgb"].shape == (64, 64, 3)
            try:
                env.reset(seed=42)
            except ValueError as error:
                assert "configure an episode camera" in str(error)
            else:
                raise AssertionError("RGB reset without a camera was accepted")
            rejects(lambda: env.step(1))

        # Gymnasium owns multiprocessing and tensor transfer, not another world.
        factory = partial(DemiEnv, PROJECT, TASK, context={"testing": True},
                          ticks_per_action=1, max_steps=10)
        workers = gym.vector.AsyncVectorEnv([factory, factory], context="spawn")
        try:
            observations, _ = workers.reset(seed=[42, 43])
            assert observations["state"].shape == (2, 4)
            observations, rewards, terminated, truncated, _ = workers.step(np.array([2, 0]))
            assert observations["state"][0, 2] > 0 and observations["state"][1, 2] < 0
            np.testing.assert_array_equal(rewards, [1, 1])
            assert not terminated.any() and not truncated.any()
        finally:
            workers.close()

    if "--gpu" in sys.argv:
        with DemiEnv(PROJECT, TASK, context={"testing": True, "rgb": True},
                     camera={"entity": "camera", "width": 64, "height": 64},
                     render_mode="rgb_array") as env:
            initial, _ = env.reset(seed=42)
            assert initial["rgb"].shape == (64, 64, 3)
            assert initial["rgb"].dtype == np.uint8 and initial["rgb"].flags.c_contiguous
            assert np.ptp(initial["rgb"].astype(np.int16)) > 0
            original = initial["rgb"].copy()
            initial["rgb"][:] = 0
            np.testing.assert_array_equal(env.render(), original)
            repeat, _ = env.reset(seed=42)
            np.testing.assert_array_equal(repeat["rgb"], original)
            _, _, _, _, info = env.step(2)
            assert info["_demi"]["fixed_tick"] == 1
    print("Native/Gym reset, action, seed, storage, multiprocessing and optional RGB checks passed")


if __name__ == "__main__":
    main()
