"""Gymnasium value conversion; all gameplay and stepping remain in C++/Lua."""

from pathlib import Path
from tempfile import TemporaryDirectory

import gymnasium as gym
import numpy as np
from gymnasium import spaces


def make_space(spec):
    kind = spec["type"].lower()
    if kind == "dict":
        return spaces.Dict({key: make_space(value) for key, value in spec["spaces"].items()})
    if kind == "discrete":
        return spaces.Discrete(spec["n"])
    if kind == "multidiscrete":
        return spaces.MultiDiscrete(spec["nvec"])
    if kind == "box":
        dtype = np.dtype(spec.get("dtype", "float32"))
        default = np.iinfo(dtype) if np.issubdtype(dtype, np.integer) else None
        low = spec.get("low", default.min if default else -np.inf)
        high = spec.get("high", default.max if default else np.inf)
        if isinstance(low, list):
            low = np.asarray(low, dtype=dtype)
        if isinstance(high, list):
            high = np.asarray(high, dtype=dtype)
        return spaces.Box(low, high, shape=tuple(spec["shape"]), dtype=dtype)
    raise ValueError(f"Unsupported episode space: {kind}")


def typed_observation(value, space):
    if isinstance(space, spaces.Dict):
        return {key: typed_observation(value[key], child) for key, child in space.spaces.items()}
    if isinstance(space, spaces.Box):
        return np.asarray(value, dtype=space.dtype)
    if isinstance(space, spaces.MultiDiscrete):
        return np.asarray(value, dtype=space.dtype)
    return int(value)


class DemiEnv(gym.Env):
    """One native world per process. Use AsyncVectorEnv with context='spawn'."""

    metadata = {"render_modes": ["rgb_array"]}

    def __init__(self, project, task_module, *, ticks_per_action=1, max_steps=1000,
                 camera=None, context=None, storage_root=None, render_mode=None):
        if render_mode not in (None, "rgb_array"):
            raise ValueError("Only rgb_array rendering is supported by this environment")
        if render_mode and camera is None:
            raise ValueError("rgb_array rendering requires a real engine camera")
        from _demi_learning import EpisodeEnvironment

        self.render_mode = render_mode
        if storage_root is not None:
            Path(storage_root).mkdir(parents=True, exist_ok=True)
        self._temporary = TemporaryDirectory(prefix="demi-episode-", dir=storage_root)
        self._native = None
        self._image_key = (camera or {}).get("key", "rgb")
        self._last_image = None
        self._last_info = None
        try:
            self._native = EpisodeEnvironment(
                str(Path(project).resolve()), task_module, self._temporary.name,
                ticks_per_action, max_steps, camera, context)
            self.descriptor = self._native.describe()
            self.observation_space = make_space(self.descriptor["observation_space"])
            self.action_space = make_space(self.descriptor["action_space"])
        except BaseException:
            self.close()
            raise

    def _observe(self, observation):
        value = typed_observation(observation, self.observation_space)
        if not self.observation_space.contains(value):
            raise ValueError("Native observation lies outside its declared space")
        if self.render_mode == "rgb_array" and isinstance(value, dict) and self._image_key in value:
            self._last_image = value[self._image_key].copy()
        return value

    def _require_native(self):
        if self._native is None:
            raise RuntimeError("Episode environment is closed")
        return self._native

    def reset(self, *, seed=None, options=None):
        native = self._require_native()
        super().reset(seed=seed)
        native_seed = int(seed) if seed is not None else int(self.np_random.integers(0, 2**63))
        observation, info = native.reset(native_seed, options)
        self._last_info = info
        return self._observe(observation), info

    def step(self, action):
        native = self._require_native()
        if not self.action_space.contains(action):
            raise ValueError("Action lies outside its declared space")
        observation, reward, terminated, truncated, info = native.step(action)
        self._last_info = info
        return self._observe(observation), reward, terminated, truncated, info

    def action_masks(self):
        from .masked import validate_mask
        if not isinstance(self.action_space, spaces.Discrete):
            raise ValueError("Action masking requires a Discrete action space")
        if self._last_info is None or "action_mask" not in self._last_info:
            raise ValueError("Task must provide info.action_mask after reset and each step")
        return validate_mask(self._last_info["action_mask"], int(self.action_space.n))

    def render(self):
        return None if self._last_image is None else self._last_image.copy()

    def close(self):
        self._last_image = None
        if self._native is not None:
            self._native.close()
            self._native = None
        if self._temporary is not None:
            self._temporary.cleanup()
            self._temporary = None
