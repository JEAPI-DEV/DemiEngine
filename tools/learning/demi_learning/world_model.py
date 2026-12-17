"""Continuous RSSM world-model learning with TorchRL's Dreamer objective.

This trains prediction, not an actor, value function or Dreamer planning agent.
"""

import copy
import json
import math
import time

import numpy as np
import torch
from torch import nn
from torch.nn import functional as F
from tensordict import TensorDict
from tensordict.nn import TensorDictModule, TensorDictSequential
from torchrl.data import Unbounded
from torchrl.modules import RSSMPosterior, RSSMPrior
from torchrl.objectives import DreamerModelLoss

from .graph import TensorGraph
from .world_replay import EpisodeReplay, collect


class WorldModel(nn.Module):
    def __init__(self, configuration):
        super().__init__()
        self.configuration = copy.deepcopy(configuration)
        self.encoder = TensorGraph(configuration['encoder'])
        self.decoder = TensorGraph(configuration['decoder'])
        self.reward = TensorGraph(configuration['reward'])
        self.continuation = TensorGraph(configuration['continuation'])
        rssm = configuration['rssm']
        self.state_dim = rssm['state_dim']
        self.belief_dim = rssm['hidden_dim']
        self.action_dim = configuration['action_dim']
        self.discrete_actions = configuration.get('discrete_actions', True)
        self.prior = RSSMPrior(Unbounded(shape=(self.action_dim,)),
                               hidden_dim=self.belief_dim, rnn_hidden_dim=self.belief_dim,
                               state_dim=self.state_dim, scale_lb=rssm.get('scale_lb', 0.1))
        self.posterior = RSSMPosterior(hidden_dim=self.belief_dim,
                                       state_dim=self.state_dim, scale_lb=rssm.get('scale_lb', 0.1))
        self.targets = configuration['targets']
        self.terminal_weight = float(configuration.get('continuation_terminal_weight', 1.0))
        if not math.isfinite(self.terminal_weight) or self.terminal_weight <= 0:
            raise ValueError('continuation_terminal_weight must be finite and positive')
        # Materialize stock LazyLinear parameters before checkpoint and export.
        observation = self.encoder.example_inputs()
        state, belief = self.initial(1, 'cpu')
        self.observe(observation, state, belief)
        self.transition(state, belief, torch.zeros(1, self.action_dim))
        prediction, reward, logits = self.predict(state, belief)
        if prediction.shape != self.target(observation).shape:
            raise ValueError('Decoder prediction shape differs from flattened reconstruction targets')
        if reward.shape != (1, 1) or logits.shape != (1, 1):
            raise ValueError('Reward and continuation heads must return [batch, 1]')

    def initial(self, batch, device):
        return (torch.zeros(batch, self.state_dim, device=device),
                torch.zeros(batch, self.belief_dim, device=device))

    def action(self, value):
        if self.discrete_actions:
            return F.one_hot(value.long(), self.action_dim).float()
        return value.float().reshape(*value.shape[:-1], self.action_dim)

    def transition(self, state, belief, action, noise=None):
        # Reuse TorchRL's trained RSSM submodules. Explicit noise makes native
        # inference reproducible and avoids hidden random operators in ONNX.
        projected = self.prior.action_state_projector(torch.cat([state, action], -1))
        belief = self.prior.rnn(projected, belief)
        mean, std = self.prior.rnn_to_prior_projector(belief)
        state = mean if noise is None else mean + std * noise
        return state, belief, mean, std

    def observe(self, observation, state, belief, noise=None):
        embedding = self.encoder(observation)['embedding']
        mean, std = self.posterior.obs_rnn_to_post_projector(torch.cat([belief, embedding], -1))
        state = mean if noise is None else mean + std * noise
        return state, belief, mean, std

    def predict(self, state, belief):
        inputs = {'features': torch.cat([state, belief], -1)}
        return (self.decoder(inputs)['prediction'], self.reward(inputs)['reward'],
                self.continuation(inputs)['logits'])

    def target(self, observation):
        targets = []
        for item in self.targets:
            value = observation[item['name']].float()
            targets.append(value.reshape(value.shape[0], -1) * item.get('scale', 1.0))
        return torch.cat(targets, -1)

    def forward(self, observations, actions):
        state, belief = self.initial(actions.shape[0], actions.device)
        state, belief, _, _ = self.observe({key: value[:, 0] for key, value in observations.items()},
                                         state, belief, torch.randn_like(state))
        outputs = {key: [] for key in ('prior_mean', 'prior_std', 'posterior_mean',
                                      'posterior_std', 'reconstruction', 'reward', 'logits', 'target')}
        for step in range(actions.shape[1]):
            state, belief, prior_mean, prior_std = self.transition(
                state, belief, self.action(actions[:, step]), torch.randn_like(state))
            observation = {key: value[:, step + 1] for key, value in observations.items()}
            state, belief, posterior_mean, posterior_std = self.observe(
                observation, state, belief, torch.randn_like(state))
            reconstruction, reward, logits = self.predict(state, belief)
            values = (prior_mean, prior_std, posterior_mean, posterior_std,
                      reconstruction, reward, logits, self.target(observation))
            for key, value in zip(outputs, values):
                outputs[key].append(value)
        return {key: torch.stack(value, 1) for key, value in outputs.items()}


class SequencePrediction(nn.Module):
    in_keys = ['observations', 'action', ('next', 'continuation')]
    out_keys = [('next', key) for key in ('prior_mean', 'prior_std', 'posterior_mean',
                'posterior_std', 'reconstruction', 'reward', 'logits', 'target')]

    def __init__(self, model):
        super().__init__()
        self.model = model

    def forward(self, data):
        observations = dict(data['observations'].items())
        predictions = self.model(observations, data['action'])
        continuation = data['next', 'continuation']
        weights = torch.where(continuation == 0, self.model.terminal_weight, 1.0)
        self.continuation_loss = F.binary_cross_entropy_with_logits(
            predictions['logits'], continuation, weight=weights)
        for key, value in predictions.items():
            data.set(('next', key), value)
        return data


def objective(model, options):
    # DreamerModelLoss expects the canonical nested world-model structure.
    sequence = SequencePrediction(model)
    identity = TensorDictModule(nn.Identity(), in_keys=[('next', 'reconstruction')],
                               out_keys=[('next', 'reco_pixels')])
    reward = TensorDictModule(nn.Identity(), in_keys=[('next', 'reward')],
                             out_keys=[('next', 'reward')])
    structure = TensorDictSequential(TensorDictSequential(sequence, identity), reward)
    loss = DreamerModelLoss(structure, global_average=True, **options)
    loss.set_keys(pixels='target')
    return loss, sequence


def inspect(config):
    model = WorldModel(config['world_model'])
    print(json.dumps({'configuration': config, 'parameters': sum(p.numel() for p in model.parameters()),
                      'scope': 'continuous RSSM world model; no actor or planner'}))


def training_batch(observations, values):
    # Observation sequences contain T+1 entries; transitions contain T entries.
    # Keep that extra axis out of TensorDict batch metadata.
    return TensorDict({'observations': TensorDict(observations, batch_size=[]),
                       'action': values['actions'],
                       'next': {'reward': values['rewards'], 'continuation': values['continuations']}}, batch_size=[])


def optimizer_for(model, specification):
    optimizer_type = getattr(torch.optim, specification['name'], None)
    if not isinstance(optimizer_type, type) or not issubclass(optimizer_type, torch.optim.Optimizer):
        raise ValueError('Unknown PyTorch optimizer')
    return optimizer_type(model.parameters(), **specification.get('kwargs', {}))


def run(args, env, config, device):
    from .world_export import export
    from .world_evaluation import evaluate

    from gymnasium import spaces

    options = config['world_model']
    if options.get('discrete_actions', True):
        if not isinstance(env.action_space, spaces.Discrete) or env.action_space.n != options['action_dim']:
            raise ValueError('Discrete action space must match world_model.action_dim')
    elif not isinstance(env.action_space, spaces.Box) or env.action_space.shape != (options['action_dim'],):
        raise ValueError('Continuous world models require a vector Box matching action_dim')
    training = config['training']
    for key in ('updates', 'sequence_length', 'batch_size'):
        if type(training[key]) is not int or training[key] <= 0:
            raise ValueError(f'training.{key} must be a positive integer')
    args.output.mkdir(parents=True, exist_ok=True)
    checkpoint_path = args.output / 'world_model.pt'
    torch.manual_seed(args.seed)
    rng = np.random.default_rng(args.seed)
    model = WorldModel(options).to(device)
    optimizer = optimizer_for(model, config['optimizer'])
    untrained = copy.deepcopy(model).eval()
    updates = 0
    transitions = 0
    if args.resume or args.command != 'train':
        checkpoint = torch.load(checkpoint_path, map_location=device, weights_only=True)
        if checkpoint.get('format_version') != 1:
            raise ValueError('Unsupported world-model checkpoint format_version')
        for key in ('world_model', 'optimizer', 'environment', 'algorithm'):
            if checkpoint['configuration'].get(key) != config.get(key):
                raise ValueError(f'Checkpoint {key} differs from the current Lua task')
        model.load_state_dict(checkpoint['model'])
        optimizer.load_state_dict(checkpoint['optimizer'])
        untrained.load_state_dict(checkpoint['untrained'])
        updates = checkpoint['updates']
        transitions = checkpoint['transitions']
        if args.resume:
            torch.set_rng_state(checkpoint['torch_rng'].cpu())
            rng.bit_generator.state = checkpoint['numpy_rng']
            if device == 'cuda' and checkpoint.get('cuda_rng') is not None:
                torch.cuda.set_rng_state_all([value.cpu() for value in checkpoint['cuda_rng']])
    with env:
        if args.command == 'train':
            started = time.perf_counter()
            episodes = collect(env, args.steps, args.seed + transitions,
                               config['environment']['max_steps'])
            held_out = set(range(config['evaluation']['seed'],
                                 config['evaluation']['seed'] + args.episodes))
            if any(episode['seed'] in held_out for episode in episodes):
                raise ValueError('Training episode seeds overlap held-out evaluation seeds')
            replay = EpisodeReplay(episodes, training['sequence_length'])
            loss_function, sequence = objective(model, options.get('loss', {}))
            model.train()
            losses = {}
            additional_updates = training['updates']
            for update in range(additional_updates):
                observations, values = replay.sample(training['batch_size'], rng, device)
                loss_values, _ = loss_function(training_batch(observations, values))
                continuation = sequence.continuation_loss
                total = sum(loss_values.values()).sum() + options.get('continuation_weight', 1.0) * continuation
                if not torch.isfinite(total):
                    raise ValueError('World model produced a non-finite loss')
                optimizer.zero_grad()
                total.backward()
                nn.utils.clip_grad_norm_(model.parameters(), training.get('max_grad_norm', 100.0))
                optimizer.step()
                losses = {key: value.item() for key, value in loss_values.items()}
                losses['continuation'] = continuation.item()
                if update % max(1, additional_updates // 10) == 0:
                    print(json.dumps({'update': updates + update + 1, 'loss': total.item()}), flush=True)
            updates += additional_updates
            transitions += sum(len(episode['actions']) for episode in episodes)
            checkpoint_temporary = checkpoint_path.with_suffix('.pt.tmp')
            torch.save({'format_version': 1, 'configuration': config, 'model': model.state_dict(),
                        'optimizer': optimizer.state_dict(), 'untrained': untrained.state_dict(),
                        'updates': updates, 'transitions': transitions, 'torch_rng': torch.get_rng_state(),
                        'numpy_rng': rng.bit_generator.state,
                        'cuda_rng': torch.cuda.get_rng_state_all() if device == 'cuda' else None}, checkpoint_temporary)
            checkpoint_temporary.replace(checkpoint_path)
            (args.output / 'learning.json').write_text(json.dumps(config, indent=2) + '\n')
            (args.output / 'training.json').write_text(json.dumps({
                'format_version': 1, 'device': device, 'updates': updates, 'transitions': transitions,
                'additional_updates': additional_updates, 'additional_transitions': args.steps,
                'resumed': args.resume, 'losses': losses,
                'replay': {'episodes': len(episodes),
                           'terminal_episodes': sum(bool(episode['continuations'][-1, 0] == 0) for episode in episodes),
                           'short_episodes': sum(len(episode['actions']) < training['sequence_length'] for episode in episodes),
                           'sequence_windows_by_length': {str(bucket['length']): int(bucket['ends'][-1])
                                                          for bucket in replay.buckets}},
                'seconds': time.perf_counter() - started}, indent=2) + '\n')
        model.eval()
        if args.command in ('train', 'evaluate'):
            report = evaluate(model, untrained, env, config, args.episodes, device)
            report.update(updates=updates, transitions=transitions, device=device)
            (args.output / 'evaluation.json').write_text(json.dumps(report, indent=2) + '\n')
            print(json.dumps(report, indent=2))
    if args.command in ('train', 'export'):
        destinations = export(model, args.output, config)
        if args.install:
            from .exporting import install
            for label, path in destinations.items():
                install(args.demi_executable, args.project, path, config['export'][label + '_asset_id'])
        print(json.dumps({key: str(value) for key, value in destinations.items()}))
