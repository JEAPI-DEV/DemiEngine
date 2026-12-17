"""Report task-owned episode feedback without changing policy observations."""

import math
from collections import Counter


def episode_record(seed, info, *, success, steps, total_return, truncated,
                   initial_identity=None, identity_key=None, diagnostics_key=None):
    feedback = {}
    if diagnostics_key:
        raw = info.get(diagnostics_key, {})
        if not isinstance(raw, dict):
            raise ValueError(f"Episode info.{diagnostics_key} must be a flat numeric object")
        for key, value in raw.items():
            if not isinstance(key, str) or isinstance(value, bool) or not isinstance(value, (int, float)):
                raise ValueError(f"Episode info.{diagnostics_key}.{key} must be a finite number")
            if not math.isfinite(value):
                raise ValueError(f"Episode info.{diagnostics_key}.{key} must be a finite number")
            feedback[key] = value
    reason = info.get("failure_reason")
    if reason is not None and not isinstance(reason, str):
        raise ValueError("Episode info.failure_reason must be a string")
    if success:
        reason = None
    elif not reason:
        reason = "timeout" if truncated else "terminated"
    return {"seed": seed, "success": success, "steps": steps, "return": total_return,
            "initial_identity": initial_identity, "identity_info_key": identity_key,
            "feedback_info_key": diagnostics_key, "feedback": feedback, "failure_reason": reason}


def aggregate_diagnostics(records):
    totals = Counter()
    counts = Counter()
    reasons = Counter()
    for record in records:
        # Task feedback is cumulative within an episode. Read only its final
        # snapshot, never sum the repeated intermediate snapshots over time.
        for key, value in record["feedback"].items():
            totals[key] += value
            counts[key] += 1
        if record["failure_reason"]:
            reasons[record["failure_reason"]] += 1
    return {"feedback_totals": dict(totals),
            "feedback_means": {key: value / counts[key] for key, value in totals.items()},
            "feedback_episode_counts": dict(counts), "failure_reasons": dict(reasons)}
