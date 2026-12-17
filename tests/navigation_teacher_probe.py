"""Qualify the procedural task's teacher against real engine collisions/capture."""

import argparse
import json
from itertools import combinations
from pathlib import Path

import numpy as np
from demi_learning import DemiEnv


def qualify(project, task, output):
    with DemiEnv(project, task) as initial:
        configuration = initial.descriptor["learning"]["environment"]
    reports = {}
    for pool, start, count in (("train", 4103, 128), ("validation", 200000, 32), ("test", 400000, 32)):
        options = dict(configuration)
        options["context"] = {**options.get("context", {}), "training": True,
                              "supervision": True, "map_pool": pool}
        layouts, failures, lengths = set(), [], []
        successes = fallbacks = mask_checks = 0
        with DemiEnv(project, task, **options) as env:
            first, first_info = env.reset(seed=start)
            repeated, repeated_info = env.reset(seed=start)
            assert first_info["layout_id"] == repeated_info["layout_id"]
            for key in first:
                assert np.array_equal(first[key], repeated[key]), key
            for seed in range(start, start + count):
                observation, info = env.reset(seed=seed)
                previous_reward = info.get("feedback", {}).get("episode_reward", 0)
                layouts.add(info["layout_id"])
                assert info["path_length"] >= 4
                fallbacks += int(info["layout_fallback"])
                for step in range(configuration["max_steps"]):
                    expert = info["expert_action"]
                    if "action_mask" in info:
                        mask = info["action_mask"]
                        assert len(mask) == 5 and all(isinstance(value, bool) for value in mask)
                        assert mask[0], "Stop must always remain valid"
                        assert mask[expert], (pool, seed, step, expert, mask)
                        mask_checks += 1
                    observation, reward, terminated, truncated, info = env.step(expert)
                    if "feedback" in info:
                        current_reward = info["feedback"]["episode_reward"]
                        assert abs(reward - (current_reward - previous_reward)) < 1e-6
                        previous_reward = current_reward
                    if terminated or truncated:
                        break
                lengths.append(step + 1)
                if info["success"]:
                    successes += 1
                else:
                    failures.append({"seed": seed, "layout_id": info["layout_id"],
                                     "distance": info["distance"]})
                if (seed - start + 1) % 16 == 0:
                    print(pool, seed - start + 1, "successes", successes, flush=True)
        reports[pool] = {"episodes": count, "successes": successes,
                         "layout_count": len(layouts), "layout_ids": sorted(layouts),
                         "failures": failures, "fallbacks": fallbacks,
                         "mean_steps": float(np.mean(lengths)),
                         "mask_checks": mask_checks, "observation_keys": sorted(first)}
    for left, right in combinations(reports, 2):
        assert not set(reports[left]["layout_ids"]) & set(reports[right]["layout_ids"]), \
            f"Geometry overlap between {left} and {right}"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(reports, indent=2) + "\n")
    print(json.dumps({pool: {key: value for key, value in report.items() if key != "layout_ids"}
                      for pool, report in reports.items()}, indent=2))
    assert all(report["successes"] == report["episodes"] for report in reports.values()), \
        "Teacher failed native collision qualification"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, default=Path("examples/neural_navigation"))
    parser.add_argument("--output", type=Path, default=Path("build/learning/map-teacher-probe/report.json"))
    args = parser.parse_args()
    qualify(args.project.resolve(), "script://scripts/learning.lua", args.output)
