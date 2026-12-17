"""Generic PPO computation for engine-owned task and model descriptions."""

import argparse
import json
import time
import sys
from pathlib import Path

from gymnasium import spaces

import numpy as np
import torch
from stable_baselines3 import PPO

from .environment import DemiEnv
from .exporting import export, install
from .graph import TensorGraph, module_type
from .policies import GraphPolicy
from .features import GraphFeatures
from .evaluation_diagnostics import episode_record, aggregate_diagnostics
from .demonstrations import demonstrations, demonstration_rounds
from .identity_audit import TrainingIdentities, load_training_identities, identity, evaluation_audit


def environment(project, task, *, configure=True, evaluation=False):
    env = DemiEnv(project, task)
    configuration = env.descriptor.get("learning")
    if not configuration:
        env.close()
        raise ValueError("Task describe() must return project-owned learning configuration")
    if configuration.get("format_version") != 1:
        env.close()
        raise ValueError("Learning configuration requires format_version 1")
    options = dict(configuration.get("environment", {}))
    if evaluation:
        options["context"] = {**options.get("context", {}), **configuration.get("evaluation", {}).get("context", {})}
    if options and configure:
        env.close()
        env = DemiEnv(project, task, **options)
    return env, configuration


def create_model(env, config, device, seed):
    if not isinstance(env.action_space, spaces.Discrete):
        raise ValueError("The current PPO policy trainer/exporter requires a Discrete action space")
    algorithm = dict(config["algorithm"])
    name = algorithm.pop("name", "PPO")
    if name == "RecurrentPPO":
        from .recurrent import create_recurrent_model
        return create_recurrent_model(env, config, device, seed, GraphFeatures)
    if name == "MaskablePPO":
        from .masked import create_masked_model
        return create_masked_model(env, config, device, seed, GraphFeatures)
    if name != "PPO":
        raise ValueError(f"Unsupported policy algorithm: {name}")
    policy = config.get("policy", {})
    optimizer = config.get("optimizer", {"name": "Adam"})
    optimizer_type = getattr(torch.optim, optimizer["name"], None)
    if not isinstance(optimizer_type, type) or not issubclass(optimizer_type, torch.optim.Optimizer):
        raise ValueError("Unknown PyTorch optimizer")
    return PPO(GraphPolicy, env, device=device, seed=seed, verbose=1,
               policy_kwargs={"features_extractor_class": GraphFeatures,
                              "features_extractor_kwargs": {"graph": config["model"]},
                              "normalize_images": False,
                              "net_arch": {"pi": policy.get("actor", []),
                                           "vf": policy.get("critic", [])},
                              "activation_fn": module_type(policy.get("activation", "ReLU")),
                              "optimizer_class": optimizer_type,
                              "optimizer_kwargs": optimizer.get("kwargs", {})}, **algorithm)


def evaluate(model, project, task, seeds, training_identities=None):
    results = {}
    labels = ["random", "trained"]
    probe, configuration = environment(project, task, configure=False)
    probe.close()
    recurrent = configuration["algorithm"]["name"] == "RecurrentPPO"
    masked = configuration["algorithm"]["name"] == "MaskablePPO"
    if recurrent and configuration["evaluation"].get("ablate_memory", False):
        labels.append("memory_reset")
    audit_key = configuration.get("evaluation", {}).get("disjoint_info_key")
    if audit_key and not training_identities:
        raise ValueError("Disjoint evaluation requires verified training identity metadata")
    evaluated_identities = set()
    reset_identities = {}
    for label in labels:
        rewards, successes, lengths = [], [], []
        episode_records = []
        env, config = environment(project, task, evaluation=True)
        with env:
            for seed in seeds:
                observation, info = env.reset(seed=seed)
                initial_identity = info.get(audit_key) if audit_key else None
                if audit_key:
                    identifier = identity(info, audit_key)
                    previous_identifier = reset_identities.setdefault(seed, identifier)
                    if identifier != previous_identifier:
                        raise ValueError(f"Reset identity differs across policies for seed {seed}")
                    evaluated_identities.add(identifier)
                env.action_space.seed(seed)
                total = 0.0
                state = None
                episode_start = np.ones(1, dtype=bool)
                for step in range(config.get("environment", {}).get("max_steps", 1000)):
                    if label == "random":
                        action = env.action_space.sample(mask=env.action_masks().astype(np.int8)) if masked else env.action_space.sample()
                    else:
                        if label == "memory_reset":
                            state = None
                            episode_start[:] = True
                        prediction_options = {"action_masks": env.action_masks()} if masked else {}
                        action, state = model.predict(observation, state=state,
                            episode_start=episode_start, deterministic=True, **prediction_options)
                    observation, reward, terminated, truncated, info = env.step(action)
                    episode_start[:] = terminated or truncated
                    total += reward
                    if terminated or truncated:
                        break
                rewards.append(total)
                successes.append(bool(info.get("success", False)))
                lengths.append(step + 1)
                episode_records.append(episode_record(seed, info, success=successes[-1],
                    steps=step + 1, total_return=total, truncated=truncated or not terminated,
                    initial_identity=initial_identity, identity_key=audit_key,
                    diagnostics_key=config.get("evaluation", {}).get("diagnostics_info_key")))
        results[label] = {"episodes": len(seeds), "mean_return": float(np.mean(rewards)),
                          "success_rate": float(np.mean(successes)), "mean_steps": float(np.mean(lengths)),
                          "action_masking": masked,
                          "episode_records": episode_records,
                          "diagnostics": aggregate_diagnostics(episode_records)}
    report = {"seeds": seeds, "results": results, "configuration": configuration,
            "evaluation_note": "Fixed held-out seeds; exploratory comparison, not an independent generalization claim."}
    if audit_key:
        report["identity_audit"] = evaluation_audit(audit_key, training_identities, evaluated_identities)
        report["identity_audit"]["reset_identities"] = reset_identities
    return report





def validate_checkpoint_configuration(saved, current):
    for key in ("model", "policy", "optimizer"):
        if saved.get(key) != current.get(key):
            raise ValueError(f"Checkpoint {key} differs from the current Lua task; choose another output directory")
    if saved.get("algorithm", {}).get("name", "PPO") != current.get("algorithm", {}).get("name", "PPO"):
        raise ValueError("Checkpoint training algorithm differs from the current Lua task")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["train", "evaluate", "export", "inspect"])
    parser.add_argument("--project", type=Path, required=True)
    parser.add_argument("--task", required=True)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--demi-executable", type=Path)
    parser.add_argument("--install", action="store_true")
    parser.add_argument("--steps", type=int)
    parser.add_argument("--episodes", type=int)
    parser.add_argument("--seed", type=int)
    parser.add_argument("--device", choices=["auto", "cpu", "cuda"])
    parser.add_argument("--resume", action="store_true")
    parser.add_argument("--initialize-from", type=Path)
    args = parser.parse_args()
    args.project = args.project.resolve()
    if args.project.is_file():
        args.project = args.project.parent
    if args.steps is not None and args.steps <= 0:
        parser.error("--steps must be positive")
    if args.episodes is not None and args.episodes <= 0:
        parser.error("--episodes must be positive")
    if args.resume and args.command != "train":
        parser.error("--resume is only valid with train")
    if args.initialize_from and (args.resume or args.command != "train"):
        parser.error("--initialize-from requires a new train run, without --resume")
    if args.install and args.command not in ("train", "export"):
        parser.error("--install requires train or export")
    torch.set_num_threads(2)
    env, config = environment(args.project, args.task, configure=args.command != "inspect")
    training = config["training"]
    evaluation = config["evaluation"]
    args.seed = args.seed if args.seed is not None else training["seed"]
    args.episodes = args.episodes if args.episodes is not None else evaluation["episodes"]
    args.steps = args.steps if args.steps is not None else training["steps"]
    selected = args.device or training["device"]
    requested_device = selected
    if selected == "auto":
        selected = "cuda" if torch.cuda.is_available() else "cpu"
    if requested_device == "auto" and selected == "cpu":
        print("[demi] [learning] warning: GPU training unavailable in this PyTorch "
              "installation; selecting CPU for this job.", file=sys.stderr)
    if selected == "cuda" and not torch.cuda.is_available():
        env.close()
        parser.error("CUDA requested but unavailable in this PyTorch installation")
    if args.command == "inspect":
        if config["algorithm"]["name"] == "DreamerWorldModel":
            from .world_model import inspect
            inspect(config)
            env.close()
            return
        network = TensorGraph(config["model"])
        network(network.example_inputs())
        print(json.dumps(config))
        env.close()
        return
    if args.output is None:
        args.output = args.project / "build" / "learning"
    args.output.mkdir(parents=True, exist_ok=True)
    name = config["algorithm"]["name"]
    if name == "DreamerWorldModel":
        if args.initialize_from:
            parser.error("World-model checkpoints use --resume; policy initialization is not supported")
        from .world_model import run
        run(args, env, config, selected)
        return
    if name == "RecurrentPPO":
        from sb3_contrib import RecurrentPPO
        algorithm_class = RecurrentPPO
        if demonstration_rounds(config.get("demonstration")):
            env.close()
            parser.error("RecurrentPPO requires sequence training; shuffled demonstration warmup is not supported")
    elif name == "MaskablePPO":
        from sb3_contrib import MaskablePPO
        algorithm_class = MaskablePPO
    elif name == "PPO":
        algorithm_class = PPO
    else:
        env.close()
        parser.error(f"Unsupported learning algorithm: {name}")
    checkpoint = args.output / "ppo.zip"
    configuration_path = args.output / "learning.json"
    if args.resume or args.command != "train":
        if not configuration_path.is_file():
            raise ValueError("Checkpoint has no learning.json architecture record; train with demi learn first")
        saved = json.loads(configuration_path.read_text())
        validate_checkpoint_configuration(saved, config)
    audit_key = evaluation.get("disjoint_info_key")
    identity_path = args.output / "training-identities.json"
    training_records = None
    initial_parameters = None
    initialization = None
    if args.initialize_from:
        from .initialization import read_initialization
        initial_parameters, training_records, initialization = read_initialization(
            args.initialize_from, config, selected, audit_key)
    if audit_key:
        if args.resume or args.command != "train":
            training_records = load_training_identities(identity_path, audit_key)
        if args.command == "train":
            env = TrainingIdentities(env, audit_key, training_records)
    with env:
        if args.command == "train":
            if args.resume:
                algorithm_options = dict(config["algorithm"])
                algorithm_options.pop("name", None)
                model = algorithm_class.load(checkpoint, env=env, device=selected,
                                 seed=args.seed, **algorithm_options)
            else:
                model = create_model(env, config, selected, args.seed)
                if initial_parameters is not None:
                    model.policy.load_state_dict(initial_parameters, strict=True)
            demonstration_report = None
            if not args.resume or config.get("demonstration", {}).get("on_resume", False):
                demonstration_report = demonstrations(model, env, config.get("demonstration"), args.seed, resuming=args.resume or args.initialize_from is not None)
            started = time.perf_counter()
            previous = model.num_timesteps
            model.learn(total_timesteps=args.steps, reset_num_timesteps=not args.resume)
            model.save(checkpoint)
            if audit_key:
                env.save(identity_path)
                training_records = env.records
            configuration_path.write_text(json.dumps(config, indent=2) + "\n")
            (args.output / "training.json").write_text(json.dumps({"format_version": 1,
                "device": selected, "seed": model.seed, "timesteps": model.num_timesteps,
                "additional_timesteps": model.num_timesteps - previous,
                "training_seconds": time.perf_counter() - started, "resumed": args.resume,
                "action_names": config.get("action_names"),
                "initialization": initialization,
                "demonstration": demonstration_report}, indent=2) + "\n")
        else:
            model = algorithm_class.load(checkpoint, device=selected)
    if args.command in ("train", "export"):
        if name == "RecurrentPPO":
            from .recurrent import export_recurrent
            destination = export_recurrent(model, args.output, config)
        elif name == "MaskablePPO":
            from .masked import export_masked
            destination = export_masked(model, args.output, config)
        else:
            destination = export(model, args.output, config)
        print(destination)
        if args.install:
            if args.demi_executable is None:
                parser.error("--install requires --demi-executable")
            asset_id = config["export"]["asset_id"]
            install(args.demi_executable, args.project, destination, asset_id)
    if args.command in ("train", "evaluate"):
        report = evaluate(model, args.project, args.task, list(range(evaluation["seed"], evaluation["seed"] + args.episodes)), training_records)
        report.update(training_timesteps=model.num_timesteps, device=selected)
        (args.output / "evaluation.json").write_text(json.dumps(report, indent=2) + "\n")
        print(json.dumps(report, indent=2))
        if not report.get("identity_audit", {}).get("passed", True):
            raise ValueError("Evaluation identities overlap training; see evaluation.json identity_audit")


if __name__ == "__main__":
    main()
