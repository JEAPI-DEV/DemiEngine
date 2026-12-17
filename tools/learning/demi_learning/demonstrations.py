"""Task-labelled imitation and dataset aggregation for feedforward policies."""

import numpy as np
import torch
from gymnasium import spaces
from stable_baselines3.common.utils import obs_as_tensor


def demonstration_rounds(configuration):
    """Normalize the authored single collection or explicit recovery rounds."""
    if not configuration:
        return []
    if "rounds" in configuration:
        rounds = configuration["rounds"]
        if not isinstance(rounds, list):
            raise ValueError("Demonstration rounds must be an array")
    elif configuration.get("steps", 0):
        rounds = [configuration]
    else:
        return []
    normalized = []
    for item in rounds:
        if not isinstance(item, dict):
            raise ValueError("Each demonstration round must be an object")
        count = item.get("steps")
        epochs = item.get("epochs", configuration.get("epochs", 1))
        probability = item.get("policy_probability", 0.0)
        when = item.get("when", "always")
        if type(count) is not int or count <= 0:
            raise ValueError("Demonstration steps must be positive")
        if type(epochs) is not int or epochs < 0:
            raise ValueError("Demonstration epochs must be nonnegative")
        if isinstance(probability, bool) or not isinstance(probability, (int, float)) or not 0 <= probability <= 1:
            raise ValueError("Demonstration policy_probability must be between zero and one")
        if when not in ("always", "fresh", "resume"):
            raise ValueError("Demonstration when must be always, fresh or resume")
        normalized.append({"steps": count, "epochs": epochs, "policy_probability": probability, "when": when})
    return normalized


def train_dataset(model, observations, labels, count, epochs, batch_size, rng, round_index, masks=None):
    model.policy.set_training_mode(True)
    optimizer = model.policy.optimizer
    metrics = []
    for epoch in range(epochs):
        indices = rng.permutation(count)
        loss_sum = torch.zeros((), device=model.device)
        correct = torch.zeros((), device=model.device)
        for start in range(0, count, batch_size):
            batch = indices[start:start + batch_size]
            # Fancy indexing owns the batch. GraphFeatures accepts authored HWC
            # directly, retaining raw image/integer dtypes without deep copies.
            values = {key: value[batch] for key, value in observations.items()}
            options = {"action_masks": masks[batch]} if masks is not None else {}
            distribution = model.policy.get_distribution(obs_as_tensor(values, model.device), **options)
            targets = torch.as_tensor(labels[batch], device=model.device)
            loss = -distribution.log_prob(targets).mean()
            with torch.no_grad():
                correct += (distribution.get_actions(deterministic=True).reshape(-1) == targets).sum()
            optimizer.zero_grad()
            loss.backward()
            optimizer.step()
            loss_sum += loss.detach() * len(batch)
        metric = {"epoch": epoch + 1, "samples": count, "loss": float(loss_sum) / count,
                  "accuracy": float(correct) / count}
        metrics.append(metric)
        print(f"[demi] [demonstration] round={round_index} epoch={epoch + 1}/{epochs} "
              f"samples={count} loss={metric['loss']:.6f} accuracy={metric['accuracy']:.4f}", flush=True)
    return metrics


def demonstrations(model, env, configuration, seed, *, resuming=False):
    mode = "resume" if resuming else "fresh"
    rounds = [item for item in demonstration_rounds(configuration) if item["when"] in ("always", mode)]
    if not rounds:
        return
    if not isinstance(env.action_space, spaces.Discrete):
        raise ValueError("Demonstration warmup currently requires a Discrete action space")
    if hasattr(model.policy, "lstm_actor"):
        raise ValueError("RecurrentPPO requires sequence training; shuffled demonstration warmup is not supported")
    batch_size = configuration.get("batch_size", 128)
    if type(batch_size) is not int or batch_size <= 0:
        raise ValueError("Demonstration batch_size must be positive")
    total = sum(item["steps"] for item in rounds)
    observation, info = env.reset(seed=seed)
    observations = {key: np.empty((total, *np.asarray(value).shape), dtype=np.asarray(value).dtype)
                    for key, value in observation.items()}
    labels = np.empty(total, dtype=np.int64)
    from sb3_contrib import MaskablePPO
    masked = isinstance(model, MaskablePPO)
    masks = np.empty((total, int(env.action_space.n)), dtype=np.bool_) if masked else None
    optimizer = model.policy.optimizer
    previous_rates = [group["lr"] for group in optimizer.param_groups]
    collection_rng = np.random.default_rng(seed)
    training_rng = np.random.default_rng(seed)
    collected = 0
    reports = []
    try:
        if "learning_rate" in configuration:
            for group in optimizer.param_groups:
                group["lr"] = configuration["learning_rate"]
        for round_index, item in enumerate(rounds, start=1):
            if round_index > 1:
                observation, info = env.reset(seed=seed + collected)
            print(f"[demi] [demonstration] round={round_index}/{len(rounds)} "
                  f"collect={item['steps']} policy_probability={item['policy_probability']}", flush=True)
            learner_actions = 0
            disagreements = 0
            correction_pairs = {}
            other_pairs = 0
            for index in range(item["steps"]):
                if "expert_action" not in info:
                    raise ValueError("Demonstration warmup requires task info.expert_action")
                expert_action = int(info["expert_action"])
                if not env.action_space.contains(expert_action):
                    raise ValueError("Demonstration expert_action lies outside the action space")
                for key, value in observation.items():
                    observations[key][collected] = value
                labels[collected] = expert_action
                if masked:
                    mask = env.get_wrapper_attr("action_masks")()
                    if not mask[expert_action]:
                        raise ValueError("Demonstration expert_action is forbidden by task action_mask")
                    masks[collected] = mask
                action = expert_action
                if collection_rng.random() < item["policy_probability"]:
                    # Only observations reach predict. The expert remains a
                    # training target even when learner mistakes drive the world.
                    options = {"action_masks": masks[collected]} if masked else {}
                    action, _ = model.predict(observation, deterministic=True, **options)
                    action = int(np.asarray(action).item())
                    learner_actions += 1
                    if action != expert_action:
                        disagreements += 1
                        pair = (action, expert_action)
                        if pair in correction_pairs or len(correction_pairs) < 5:
                            correction_pairs[pair] = correction_pairs.get(pair, 0) + 1
                        else:
                            other_pairs += 1
                observation, _, terminated, truncated, info = env.step(action)
                collected += 1
                if (terminated or truncated) and index + 1 < item["steps"]:
                    observation, info = env.reset(seed=seed + collected)
                if (index + 1) % 2048 == 0 or index + 1 == item["steps"]:
                    print(f"[demi] [demonstration] round={round_index} "
                          f"collected={index + 1}/{item['steps']} aggregate={collected}", flush=True)
            metrics = train_dataset(model, observations, labels, collected, item["epochs"],
                                    batch_size, training_rng, round_index, masks)
            reports.append({"round": round_index, "collected_samples": item["steps"],
                "aggregate_samples": collected, "policy_probability": item["policy_probability"],
                "learner_actions": learner_actions, "learner_expert_disagreements": disagreements,
                "learner_expert_disagreement_rate": disagreements / learner_actions if learner_actions else None,
                "correction_pairs": [{"learner_action": pair[0], "expert_action": pair[1], "count": count}
                                     for pair, count in sorted(correction_pairs.items())],
                "other_correction_pairs": other_pairs,
                "training_loss": sum(metric["loss"] for metric in metrics) / len(metrics) if metrics else None,
                "training_accuracy": sum(metric["accuracy"] for metric in metrics) / len(metrics) if metrics else None,
                "epochs": metrics})
            print(f"[demi] [demonstration] round={round_index} learner_actions={learner_actions} "
                  f"learner_expert_disagreements={disagreements}", flush=True)
    finally:
        for group, rate in zip(optimizer.param_groups, previous_rates):
            group["lr"] = rate

    return {"samples": collected, "rounds": reports,
            "note": "Learner/expert disagreement measures label mismatch, not automatic evidence that the learner action is wrong."}
