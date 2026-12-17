"""Explicit weight initialization; optimizer/counters always start fresh."""

import json
from pathlib import Path

from stable_baselines3.common.save_util import load_from_zip_file

from .identity_audit import load_training_identities


def read_initialization(path, configuration, device, audit_key):
    path = Path(path).resolve()
    checkpoint = path / "ppo.zip" if path.is_dir() else path
    record = checkpoint.parent / "learning.json"
    if not record.is_file():
        raise ValueError("Weight initialization requires the source learning.json record")
    source = json.loads(record.read_text())
    if source.get("format_version") != 1:
        raise ValueError("Unsupported initialization configuration format")
    for key in ("model", "policy"):
        if source.get(key) != configuration.get(key):
            raise ValueError(f"Initial weights have a different {key} architecture")
    _, parameters, _ = load_from_zip_file(checkpoint, device=device)
    if not isinstance(parameters, dict) or "policy" not in parameters:
        raise ValueError("Initial checkpoint has no policy parameters")
    identities = None
    if audit_key:
        identities = load_training_identities(checkpoint.parent / "training-identities.json", audit_key)
    provenance = {"checkpoint": str(checkpoint), "algorithm": source.get("algorithm", {}).get("name"),
                  "optimizer_restored": False, "counters_restored": False}
    return parameters["policy"], identities, provenance
