"""Bounded, episode-preserving replay of native engine transitions."""

import numpy as np
import torch


class EpisodeReplay:
    def __init__(self, episodes, sequence_length):
        if type(sequence_length) is not int or sequence_length <= 0:
            raise ValueError('Replay sequence_length must be a positive integer')
        self.episodes = episodes
        self.sequence_length = sequence_length
        grouped = {}
        for index, episode in enumerate(episodes):
            transition_count = len(episode['actions'])
            if transition_count == 0:
                continue
            length = min(sequence_length, transition_count)
            grouped.setdefault(length, []).append((index, transition_count - length + 1))
        self.buckets = []
        for length, members in sorted(grouped.items()):
            self.buckets.append({'length': length,
                                 'episodes': np.asarray([index for index, _ in members]),
                                 'ends': np.cumsum([count for _, count in members])})
        self.bucket_ends = np.cumsum([bucket['ends'][-1] for bucket in self.buckets])
        if not len(self.bucket_ends):
            raise ValueError('Replay requires at least one native transition')

    def sample(self, batch_size, rng, device):
        # Select a length bucket by its number of valid windows. Each batch has
        # one actual length, so early terminal episodes need neither padding nor
        # fake transitions and remain eligible even when shorter than requested.
        bucket_index = np.searchsorted(self.bucket_ends, rng.integers(self.bucket_ends[-1]), side='right')
        bucket = self.buckets[bucket_index]
        length = bucket['length']
        ends = bucket['ends']
        indices = rng.integers(0, ends[-1], size=batch_size)
        local_episodes = np.searchsorted(ends, indices, side='right')
        starts = indices - np.where(local_episodes > 0, ends[np.maximum(local_episodes - 1, 0)], 0)
        episode_indices = bucket['episodes'][local_episodes]
        observations = {}
        for key in self.episodes[0]['observations']:
            observations[key] = torch.as_tensor(np.stack([
                self.episodes[episode]['observations'][key][start:start + length + 1]
                for episode, start in zip(episode_indices, starts)]), device=device)
        values = {}
        for key in ('actions', 'rewards', 'continuations'):
            values[key] = torch.as_tensor(np.stack([
                self.episodes[episode][key][start:start + length]
                for episode, start in zip(episode_indices, starts)]), device=device)
        return observations, values


def collect(env, steps, seed, max_episode_steps, *, max_episodes=None):
    """Store o[t], a[t], r[t+1], o[t+1]; reset observations never cross episodes."""
    episodes = []
    collected = 0
    episode_index = 0
    env.action_space.seed(seed)
    while collected < steps and (max_episodes is None or episode_index < max_episodes):
        observation, _ = env.reset(seed=seed + episode_index)
        if not isinstance(observation, dict):
            raise ValueError('World models require named Dict observations')
        observations = {key: [np.asarray(value).copy()] for key, value in observation.items()}
        actions, rewards, continuations = [], [], []
        for _ in range(min(max_episode_steps, steps - collected)):
            action = env.action_space.sample()
            observation, reward, terminated, truncated, _ = env.step(action)
            for key, value in observation.items():
                observations[key].append(np.asarray(value).copy())
            actions.append(action)
            rewards.append([reward])
            # A time limit is not an absorbing terminal state.
            continuations.append([0.0 if terminated else 1.0])
            collected += 1
            if terminated or truncated:
                break
        episodes.append({'observations': {key: np.stack(value) for key, value in observations.items()},
                         'actions': np.asarray(actions), 'rewards': np.asarray(rewards, dtype=np.float32),
                         'continuations': np.asarray(continuations, dtype=np.float32),
                         'seed': seed + episode_index})
        episode_index += 1
    return episodes
