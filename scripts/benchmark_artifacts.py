"""Durable locations and provenance for native development benchmarks."""

from __future__ import annotations

from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import subprocess
import uuid
import traceback


def artifact_root() -> Path:
    configured = os.environ.get("XDG_STATE_HOME")
    state = Path(configured) if configured else Path.home() / ".local/state"
    if not state.is_absolute():
        state = Path.home() / ".local/state"
    return state / "demi-engine/benchmarks"


def create_output_prefix(workload: str) -> Path:
    timestamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    directory = artifact_root() / f"{timestamp}-{workload}-{uuid.uuid4().hex[:8]}"
    directory.mkdir(parents=True, exist_ok=False)
    return directory / "profile"


def record_context(output: Path, repository: Path, binary: Path,
                   arguments: dict) -> None:
    """Write before launch so failed runs retain their provenance too."""
    def git(*args: str) -> str | None:
        try:
            result = subprocess.run(["git", "-C", str(repository), *args],
                                    capture_output=True, text=True)
        except OSError:
            return None
        return result.stdout.strip() if result.returncode == 0 else None

    digest = None
    if binary.is_file():
        with binary.open("rb") as source:
            hasher = hashlib.sha256()
            for block in iter(lambda: source.read(1024 * 1024), b""):
                hasher.update(block)
            digest = hasher.hexdigest()
    context = {
        "format_version": 1,
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "repository": str(repository),
        "git_commit": git("rev-parse", "HEAD"),
        "git_status": git("status", "--short"),
        "binary": str(binary.resolve()),
        "binary_sha256": digest,
        "arguments": arguments,
        "output_prefix": str(output),
    }
    output.with_suffix(".context.json").write_text(
        json.dumps(context, indent=2, default=str) + "\n")


@contextmanager
def record_failures(output: Path):
    try:
        yield
    except BaseException:
        output.with_suffix(".failure.log").write_text(traceback.format_exc())
        raise
