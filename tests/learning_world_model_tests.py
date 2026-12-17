"""CPU regression tests for sequence alignment, boundaries and RSSM export."""

import sys
import tempfile
import contextlib
import io
import json
from types import SimpleNamespace
import unittest
from pathlib import Path

import numpy as np
import torch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'learning'))
from demi_learning.world_model import WorldModel, objective, training_batch, run
from demi_learning.world_replay import EpisodeReplay, collect
from demi_learning.world_export import export
from demi_learning.world_evaluation import evaluate


def graph(input_name, input_dim, output_name, output_dim):
    return {'format_version': 1, 'inputs': [{'name': input_name, 'shape': [input_dim], 'dtype': 'float32'}],
            'nodes': [{'id': 'linear', 'module': 'Linear', 'inputs': [input_name],
                       'kwargs': {'in_features': input_dim, 'out_features': output_dim}}],
            'outputs': {output_name: 'linear'}}


def configuration():
    return {'action_dim': 2, 'rssm': {'state_dim': 3, 'hidden_dim': 8},
            'encoder': graph('state', 2, 'embedding', 5),
            'decoder': graph('features', 11, 'prediction', 2),
            'reward': graph('features', 11, 'reward', 1),
            'continuation': graph('features', 11, 'logits', 1),
            'targets': [{'name': 'state'}]}


class FakeEnvironment:
    """An alignment fixture only; learning qualification uses the native engine."""
    def __init__(self):
        from gymnasium.spaces import Discrete
        self.action_space = Discrete(2)

    def reset(self, seed):
        self.value = seed * 100
        return {'state': np.array([self.value], dtype=np.float32)}, {}

    def step(self, action):
        self.value += 1
        return {'state': np.array([self.value], dtype=np.float32)}, self.value, False, self.value % 100 == 3, {}


class WorldModelTests(unittest.TestCase):
    def test_collection_preserves_terminal_observation_and_time_limit_continuation(self):
        episodes = collect(FakeEnvironment(), 9, 10, 10)
        self.assertEqual(len(episodes), 3)
        for episode in episodes:
            self.assertEqual(len(episode['observations']['state']), len(episode['actions']) + 1)
            np.testing.assert_array_equal(episode['observations']['state'][1:], episode['rewards'])
            np.testing.assert_array_equal(episode['continuations'], np.ones((3, 1)))

    def test_absorbing_terminal_has_zero_continuation(self):
        class TerminalEnvironment(FakeEnvironment):
            def step(self, action):
                observation, reward, _, truncated, info = super().step(action)
                return observation, reward, truncated, False, info

        episodes = collect(TerminalEnvironment(), 3, 10, 10)
        np.testing.assert_array_equal(episodes[0]['continuations'], [[1], [1], [0]])

    def test_replay_samples_only_contiguous_within_episode_sequences(self):
        episodes = collect(FakeEnvironment(), 9, 10, 10)
        observations, values = EpisodeReplay(episodes, 2).sample(100, np.random.default_rng(3), 'cpu')
        self.assertEqual(observations['state'].shape, (100, 3, 1))
        torch.testing.assert_close(observations['state'][:, 1:], values['rewards'])
        torch.testing.assert_close(observations['state'].diff(dim=1), torch.ones(100, 2, 1))

    def test_short_terminal_episodes_remain_trainable_without_padding(self):
        episodes = collect(FakeEnvironment(), 6, 10, 10)
        for episode in episodes:
            episode['continuations'][-1] = 0
        replay = EpisodeReplay(episodes, 16)
        observations, values = replay.sample(8, np.random.default_rng(7), 'cpu')
        self.assertEqual(observations['state'].shape, (8, 4, 1))
        self.assertEqual(values['actions'].shape, (8, 3))
        torch.testing.assert_close(values['continuations'][:, -1], torch.zeros(8, 1))
        torch.testing.assert_close(observations['state'][:, 1:], values['rewards'])

    def test_dreamer_and_continuation_losses_train_shared_model(self):
        torch.manual_seed(11)
        model = WorldModel(configuration())
        observations = {'state': torch.randn(4, 6, 2)}
        values = {'actions': torch.randint(2, (4, 5)), 'rewards': torch.randn(4, 5, 1),
                  'continuations': torch.ones(4, 5, 1)}
        loss, sequence = objective(model, {'free_nats': 0.0})
        losses, _ = loss(training_batch(observations, values))
        total = sum(losses.values()).sum() + sequence.continuation_loss
        total.backward()
        for component in (model.encoder, model.decoder, model.reward, model.continuation, model.prior, model.posterior):
            self.assertTrue(any(parameter.grad is not None and parameter.grad.abs().sum() > 0
                                for parameter in component.parameters()))

    def test_project_terminal_weight_uses_standard_bce_class_weights(self):
        model = WorldModel(configuration())
        observations = {'state': torch.randn(2, 3, 2)}
        values = {'actions': torch.zeros(2, 2, dtype=torch.int64),
                  'rewards': torch.zeros(2, 2, 1), 'continuations': torch.zeros(2, 2, 1)}
        loss, sequence = objective(model, {'free_nats': 0.0})
        torch.manual_seed(7)
        loss(training_batch(observations, values))
        ordinary = sequence.continuation_loss.detach()
        model.terminal_weight = 5.0
        torch.manual_seed(7)
        loss(training_batch(observations, values))
        torch.testing.assert_close(sequence.continuation_loss, ordinary * 5)

    def test_forecasts_never_assimilate_future_observations(self):
        class Recorder:
            def __init__(self):
                self.observed = []

            def initial(self, batch, device):
                return torch.zeros(batch, 1), torch.zeros(batch, 1)

            def observe(self, observation, state, belief):
                self.observed.append(observation['state'].item())
                return state, belief, state, state

            def action(self, value):
                return value

            def transition(self, state, belief, action):
                return state, belief, state, state

            def target(self, observation):
                return observation['state']

            def predict(self, state, belief):
                return state, state, state

        trained, untrained = Recorder(), Recorder()
        config = {'evaluation': {'seed': 10, 'context_steps': 1, 'horizons': [1, 2]},
                  'environment': {'max_steps': 3}}
        report = evaluate(trained, untrained, FakeEnvironment(), config, 1, 'cpu')
        self.assertEqual(trained.observed, [1000, 1001])
        self.assertEqual(untrained.observed, [1000, 1001])
        self.assertEqual(report['results']['trained']['forecast_count'], {'1': 1, '2': 1})

    def test_resume_restores_optimizer_and_training_counters(self):
        class VectorEnvironment(FakeEnvironment):
            def reset(self, seed):
                observation, info = super().reset(seed)
                return {'state': np.repeat(observation['state'], 2)}, info

            def step(self, action):
                observation, reward, terminated, truncated, info = super().step(action)
                return {'state': np.repeat(observation['state'], 2)}, reward, terminated, truncated, info

            def __enter__(self):
                return self

            def __exit__(self, *args):
                pass

        config = {'world_model': configuration(), 'algorithm': {'name': 'DreamerWorldModel'},
                  'training': {'updates': 2, 'sequence_length': 2, 'batch_size': 2},
                  'environment': {'max_steps': 3},
                  'optimizer': {'name': 'Adam', 'kwargs': {'lr': 0.001}},
                  'evaluation': {'seed': 2000, 'context_steps': 1, 'horizons': [1]},
                  'export': {'name': 'world'}}
        with tempfile.TemporaryDirectory() as temporary, contextlib.redirect_stdout(io.StringIO()):
            args = SimpleNamespace(output=Path(temporary), command='train', seed=10,
                                   steps=6, episodes=1, resume=False, install=False)
            run(args, VectorEnvironment(), config, 'cpu')
            args.resume = True
            args.steps = 3
            run(args, VectorEnvironment(), config, 'cpu')
            checkpoint = torch.load(Path(temporary) / 'world_model.pt', weights_only=False)
            self.assertEqual(checkpoint['updates'], 4)
            self.assertEqual(checkpoint['transitions'], 9)
            self.assertTrue(all(value['step'].item() == 4
                                for value in checkpoint['optimizer']['state'].values()))

    def test_checkpoint_and_two_step_onnx_parity(self):
        torch.manual_seed(10)
        model = WorldModel(configuration())
        restored = WorldModel(configuration())
        restored.load_state_dict(model.state_dict())
        state, belief = model.initial(2, 'cpu')
        noise = torch.randn_like(state)
        action = torch.ones(2, 2)
        for expected, actual in zip(model.transition(state, belief, action, noise),
                                    restored.transition(state, belief, action, noise)):
            torch.testing.assert_close(expected, actual)
        with tempfile.TemporaryDirectory() as temporary:
            paths = export(model, Path(temporary), {'export': {'name': 'test'}})
            self.assertEqual(set(paths), {'observe', 'imagine'})
            self.assertTrue(all(path.is_file() for path in paths.values()))
            for path in paths.values():
                contract = json.loads(path.with_suffix('.contract.json').read_text())
                for specification in [*contract['inputs'].values(), *contract['outputs'].values()]:
                    self.assertEqual(specification['shape'][0], 'batch')


if __name__ == '__main__':
    torch.set_num_threads(1)
    unittest.main()
