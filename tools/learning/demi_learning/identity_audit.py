"""Task-owned episode identities for explicit train/evaluation disjointness."""

import json

import gymnasium as gym


def identity(info, key):
    value = info.get(key)
    if not isinstance(value, str) or not value:
        raise ValueError(f"Episode reset info.{key} must be a nonempty stable identity string")
    return value


class TrainingIdentities(gym.Wrapper):
    """Record bounded summary metadata per identity, without storing trajectories."""

    def __init__(self, env, key, previous=None):
        super().__init__(env)
        self.key = key
        self.records = dict(previous or {})

    def reset(self, *, seed=None, options=None):
        observation, info = self.env.reset(seed=seed, options=options)
        actual_seed = info.get("_demi", {}).get("seed", seed)
        value = identity(info, self.key)
        record = self.records.setdefault(value, {"episodes": 0, "first_seed": actual_seed, "last_seed": actual_seed})
        record["episodes"] += 1
        record["last_seed"] = actual_seed
        return observation, info

    def save(self, path):
        document = {"format_version": 1, "info_key": self.key, "identities": self.records}
        path.write_text(json.dumps(document, indent=2, sort_keys=True) + "\n")


def load_training_identities(path, key):
    if not path.is_file():
        raise ValueError("Checkpoint lacks training-identities.json required for disjoint evaluation; train in a new output directory")
    document = json.loads(path.read_text())
    if document.get("format_version") != 1 or document.get("info_key") != key:
        raise ValueError("Checkpoint identity audit format or info_key differs from the current task")
    records = document.get("identities")
    if not isinstance(records, dict) or not records:
        raise ValueError("Checkpoint identity audit has no verified training identities")
    for value, record in records.items():
        if not isinstance(value, str) or not value or not isinstance(record, dict):
            raise ValueError("Invalid checkpoint identity audit record")
        if type(record.get("episodes")) is not int or record["episodes"] <= 0:
            raise ValueError("Invalid checkpoint identity audit episode count")
        for field in ("first_seed", "last_seed"):
            if record.get(field) is not None and type(record[field]) is not int:
                raise ValueError("Invalid checkpoint identity audit seed")
    return records


def evaluation_audit(key, training, evaluated):
    training_ids = set(training)
    evaluation_ids = set(evaluated)
    overlap = sorted(training_ids.intersection(evaluation_ids))
    return {"info_key": key, "training_identity_count": len(training_ids),
            "training_identities": sorted(training_ids),
            "evaluation_identity_count": len(evaluation_ids), "evaluation_identities": sorted(evaluation_ids),
            "training_overlap_count": len(overlap), "training_overlap": overlap, "passed": not overlap}
