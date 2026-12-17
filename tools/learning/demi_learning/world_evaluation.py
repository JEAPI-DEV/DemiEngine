"""Held-out open-loop prediction; future observations are targets only."""

import numpy as np
import torch

from .world_replay import collect


def evaluate(model, untrained, env, config, episode_count, device):
    settings = config['evaluation']
    seeds = list(range(settings['seed'], settings['seed'] + episode_count))
    horizons = settings.get('horizons', [1, 5, 10])
    context = settings.get('context_steps', 5)
    if type(context) is not int or context < 0:
        raise ValueError('evaluation.context_steps must be a nonnegative integer')
    if not horizons or any(type(value) is not int or value <= 0 for value in horizons):
        raise ValueError('evaluation.horizons must contain positive integers')
    errors = {name: {horizon: [] for horizon in horizons}
              for name in ('trained', 'untrained', 'persistence')}
    reward_errors = {name: {horizon: [] for horizon in horizons}
                     for name in ('trained', 'untrained', 'persistence')}
    continuation_errors = {name: [] for name in ('trained', 'untrained')}
    continuation_targets = []
    episode_summaries = []
    with torch.no_grad():
        for seed in seeds:
            episodes = collect(env, config['environment']['max_steps'], seed,
                               config['environment']['max_steps'], max_episodes=1)
            episode = episodes[0]
            length = len(episode['actions'])
            episode_summaries.append({'seed': seed, 'transitions': length,
                                      'terminated': bool(episode['continuations'][-1, 0] == 0),
                                      'shorter_than_context': length <= context})
            observation = {key: torch.as_tensor(value, device=device)
                           for key, value in episode['observations'].items()}
            # Nonoverlapping forecasts prevent a long episode dominating counts.
            for start in range(0, length - context, max(horizons)):
                anchor = start + context
                current = {key: value[anchor:anchor + 1] for key, value in observation.items()}
                persistence = model.target(current)
                previous_reward = episode['rewards'][anchor - 1]
                for label, network in (('trained', model), ('untrained', untrained)):
                    state, belief = network.initial(1, device)
                    state, belief, _, _ = network.observe(
                        {key: value[start:start + 1] for key, value in observation.items()}, state, belief)
                    for timestep in range(start, anchor):
                        action = torch.as_tensor(episode['actions'][timestep:timestep + 1], device=device)
                        state, belief, _, _ = network.transition(state, belief, network.action(action))
                        state, belief, _, _ = network.observe(
                            {key: value[timestep + 1:timestep + 2] for key, value in observation.items()}, state, belief)
                    for horizon in range(1, min(max(horizons), length - anchor) + 1):
                        timestep = anchor + horizon - 1
                        action = torch.as_tensor(episode['actions'][timestep:timestep + 1], device=device)
                        state, belief, _, _ = network.transition(state, belief, network.action(action))
                        prediction, reward, logits = network.predict(state, belief)
                        if label == 'trained':
                            continuation_targets.append(float(episode['continuations'][timestep, 0]))
                        continuation_errors[label].append(float((logits.sigmoid().item() - episode['continuations'][timestep, 0]) ** 2))
                        if horizon in horizons:
                            target = network.target({key: value[timestep + 1:timestep + 2] for key, value in observation.items()})
                            errors[label][horizon].append(float((prediction - target).square().mean()))
                            reward_errors[label][horizon].append(float((reward.item() - episode['rewards'][timestep, 0]) ** 2))
                            if label == 'trained':
                                errors['persistence'][horizon].append(float((persistence - target).square().mean()))
                                reward_errors['persistence'][horizon].append(float((previous_reward[0] - episode['rewards'][timestep, 0]) ** 2))
    if any(not errors['trained'][horizon] for horizon in horizons):
        raise ValueError('No evaluation forecasts for a requested horizon; use longer episodes or shorter horizons/context')
    continuation_errors['always_continue'] = [(1 - value) ** 2 for value in continuation_targets]
    return {'format_version': 1, 'seeds': seeds, 'context_steps': context,
            'episodes': episode_summaries,
            'results': {label: {'observation_mse': {str(h): float(np.mean(v)) for h, v in metrics.items()},
                               'reward_mse': {str(h): float(np.mean(v)) for h, v in reward_errors[label].items()},
                               'forecast_count': {str(h): len(v) for h, v in metrics.items()}}
                        for label, metrics in errors.items()},
            'continuation_brier': {label: float(np.mean(values))
                                   for label, values in continuation_errors.items()},
            'continuation_by_class': {
                label: {
                    name: {'count': sum(value == target for value in continuation_targets),
                           'brier': float(np.mean([error for error, value in zip(values, continuation_targets)
                                                   if value == target]))
                           if any(value == target for value in continuation_targets) else None}
                    for name, target in (('terminal', 0.0), ('nonterminal', 1.0))}
                for label, values in continuation_errors.items()},
            'continuation_targets': {'count': len(continuation_targets),
                                     'terminal_count': sum(value == 0 for value in continuation_targets)},
            'evaluation_note': 'Fixed held-out episode seeds; posterior uses context only, then action-conditioned prior rollout. No actor/planner is trained.'}
