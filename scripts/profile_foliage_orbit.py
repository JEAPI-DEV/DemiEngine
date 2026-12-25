#!/usr/bin/env python3
"""Profile a moving, rotating camera over the Alpine region.

Copies examples/terrain_3d into a private directory, installs
scripts/probes/terrain_orbit_flight.lua, runs the requested resolution, and
summarizes the per-frame FPS curve and subsystem scopes from the profile CSV.
The source project and user state are not modified. Evidence defaults to
$XDG_STATE_HOME/demi-engine/benchmarks (normally ~/.local/state). Only the
regenerable private project copy is temporary.
"""

from __future__ import annotations

import argparse
import collections
import csv
import json
import math
import os
import shutil
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

from benchmark_artifacts import create_output_prefix, record_context, record_failures

REPO = Path(__file__).resolve().parents[1]


def percentile(sorted_values: list[float], fraction: float) -> float:
    if not sorted_values:
        return 0.0
    index = min(len(sorted_values) - 1,
                 max(0, int(round((len(sorted_values) - 1) * fraction))))
    return sorted_values[index]


def select_measurement_frames(frame_rows: dict[int, dict[str, float]],
                              warmup_seconds: float) -> tuple[list, str, int | None]:
    ordered = sorted(frame_rows.items())
    has_canopy = any(v.get("Renderer3D.foliage.ready_sources", 0) > 0
                     for _, v in ordered)
    origin = "first-ready-canopy" if has_canopy else "first-ready-terrain"
    ready_frame = None
    for frame, values in ordered:
        terrain_ready = (values.get("Terrain.region.initial_preparing", 1) == 0 and
                         values.get("Terrain.region.active_tiles", 0) > 0)
        canopy_ready = values.get("Renderer3D.foliage.ready_sources", 0) > 0
        if terrain_ready and (canopy_ready or not has_canopy):
            ready_frame = frame
            break
    if ready_frame is None:
        return [], origin, None
    markers = [frame for frame, values in ordered
               if "Bench.orbit.measurement_start" in values]
    if markers:
        start = markers[0]
        age = sum(v.get("Frame.interval", 0) for frame, v in ordered
                  if ready_frame < frame <= start)
        if age < warmup_seconds * 1000:
            raise RuntimeError("Synchronized start preceded the requested warmup")
        measured = [(frame, values) for frame, values in ordered
                    if frame > start and "Frame.interval" in values]
        return measured, "synchronized-post-warmup", ready_frame
    elapsed_ms = 0.0
    measured = []
    for frame, values in ordered:
        if frame <= ready_frame or "Frame.interval" not in values:
            continue
        # Frame.interval belongs to the preceding frame. Include it only when
        # that whole interval begins after warmup. Later loading/waiting frames
        # remain measured: only the initial loading transition is excluded.
        if elapsed_ms >= warmup_seconds * 1000:
            measured.append((frame, values))
        elapsed_ms += values["Frame.interval"]
    return measured, origin, ready_frame


def summarize(frame_rows: collections.defaultdict[int, dict[str, float]],
              warmup_seconds: float = 5.0) -> dict:
    frames = []
    for frame in sorted(frame_rows):
        values = frame_rows[frame]
        if "Bench.orbit.moving" not in values:
            continue
        frames.append((frame, values))
    if not frames:
        raise RuntimeError("No moving-camera frames were captured")

    def metrics(entries: list[tuple[int, dict[str, float]]]) -> dict:
        intervals = sorted(v.get("Frame.interval", 0.0) for _, v in entries)
        fps = sorted(1000.0 / max(v, 0.001) for v in intervals)
        totals = sorted(v.get("Frame.total", 0.0) for _, v in entries)
        result = {
            "frames": len(entries),
            "duration_seconds": sum(intervals) / 1000.0,
            "waiting_collision_frames": sum("Bench.orbit.waiting_collision" in v
                                             for _, v in entries),
            "focus_lost_frames": sum(v.get("Window.focused", 1) < .5 for _, v in entries),
            "minimized_frames": sum(v.get("Window.minimized", 0) > .5 for _, v in entries),
            "fps_median": statistics.median(fps),
            "fps_p5": percentile(fps, 0.05),
            "fps_min": fps[0],
            "frame_interval_ms_median": statistics.median(intervals),
            "frame_interval_ms_p95": percentile(intervals, 0.95),
            "frame_interval_ms_p99": percentile(intervals, 0.99),
            "frame_interval_ms_max": intervals[-1],
            "frame_total_ms_median": statistics.median(totals),
            "frame_total_ms_p95": percentile(totals, 0.95),
            "frame_total_ms_p99": percentile(totals, 0.99),
            "frame_total_ms_max": totals[-1],
        }
        elapsed_ms = sum(intervals)
        result["hitches"] = {
            str(threshold): {
                "frames": sum(interval > threshold for interval in intervals),
                "per_minute": sum(interval > threshold for interval in intervals) *
                              60000.0 / max(elapsed_ms, 0.001),
            }
            for threshold in (33.333, 50.0, 100.0)
        }
        for scope in (
            "Frame.update", "Render.total", "Render.prepare_cpu",
            "Renderer3D.extract_view", "Renderer3D.directional_shadow",
            "Renderer3D.submit_meshes", "Physics3D.step",
            "Terrain.region.update", "Terrain.region.publish",
            "Renderer3D.foliage.prepare", "Graphics.gpu",
            "Renderer3D.gpu_far.prepare", "Renderer3D.gpu_far.submit",
            "Renderer3D.gpu_far.ready_sources", "Renderer3D.gpu_far.source_records",
            "Renderer3D.gpu_far.uploaded_records", "Renderer3D.gpu_far.gpu_bytes",
            "Renderer3D.gpu_far.dispatches", "Renderer3D.gpu_far.candidate_instances",
            "Renderer3D.gpu_far.sources_submitted",
            "Renderer3D.foliage.gpu_voxel_candidates",
            "Renderer3D.foliage.gpu_voxel_sources",
            "Renderer3D.foliage.gpu_shadow_dispatches",
            "Renderer3D.foliage.gpu_source_records",
            "Renderer3D.foliage.gpu_bytes",
            "Renderer3D.foliage.tier_partitions",
            "Renderer3D.foliage.copy_tier_tests", "Renderer3D.foliage.node_tier_tests",
            "Graphics.pipeline_prepare", "Graphics.pipeline_preparations",
            "Graphics.pipeline_prepare_max_ms",
        ):
            values = sorted(v[scope] for _, v in entries if scope in v)
            if values:
                result["median_" + scope] = statistics.median(values)
        return result

    forest = [(f, v) for f, v in frames
              if v.get("Renderer3D.foliage.ready_sources", 0.0) > 0.0]
    before_forest = [(f, v) for f, v in frames
                     if v.get("Renderer3D.foliage.ready_sources", 0.0) <= 0.0]
    # FPS over consecutive 1-second wall-time buckets to show how it changes
    # while moving through the landscape.
    timeline = []
    bucket = 0.0
    bucket_frames = []
    for frame, values in frames:
        interval = values.get("Frame.interval", 0.0)
        bucket_frames.append(interval)
        bucket += interval
        if bucket >= 1000.0:
            median = statistics.median(bucket_frames)
            timeline.append({
                "wall_second": len(timeline) + 1,
                "fps_median": 1000.0 / max(median, 0.001),
                "frame_interval_ms_median": median,
                "frames": len(bucket_frames),
            })
            bucket = 0.0
            bucket_frames = []

    def maximum(scope: str) -> float:
        return max((v.get(scope, 0.0) for _, v in frames), default=0.0)

    steady, warmup_origin, ready_frame = select_measurement_frames(
        frame_rows, warmup_seconds)
    turn_passes = collections.defaultdict(list)
    turn_active = []
    turn_rest = []
    for frame, values in steady:
        previous = frame_rows.get(frame - 1, {})
        for name in previous:
            if name.startswith("Bench.turn.pass."):
                turn_passes[int(name.rsplit(".", 1)[1])].append((frame, values))
        if "Bench.turn.active" in previous:
            turn_active.append((frame, values))
        if "Bench.turn.rest" in previous:
            turn_rest.append((frame, values))
    return {
        "turning": metrics(turn_active) if turn_active else None,
        "turn_rest": metrics(turn_rest) if turn_rest else None,
        "turn_passes": [{"pass": number, **metrics(entries)}
                        for number, entries in sorted(turn_passes.items())],
        "warmup_seconds": warmup_seconds,
        "warmup_origin": warmup_origin,
        "ready_frame": ready_frame,
        "measurement_start_frame": steady[0][0] if steady else None,
        "steady_movement": metrics(steady) if steady else None,
        "pipeline_preparation": {
            "all_preparations": sum(v.get("Graphics.pipeline_preparations", 0)
                                    for v in frame_rows.values()),
            "all_max_ms": max((v.get("Graphics.pipeline_prepare_max_ms", 0)
                               for v in frame_rows.values()), default=0),
            "steady_preparations": sum(v.get("Graphics.pipeline_preparations", 0)
                                       for _, v in steady),
            "steady_max_ms": max((v.get("Graphics.pipeline_prepare_max_ms", 0)
                                  for _, v in steady), default=0),
        },
        "moving_all": metrics(frames),
        "moving_before_forest": metrics(before_forest) if before_forest else None,
        "moving_with_forest": metrics(forest) if forest else None,
        "fps_timeline": timeline,
        "gpu_instance_maxima": {
            name: maximum("Renderer3D.gpu_far." + name)
            for name in ("ready_sources", "source_records", "uploaded_records",
                         "gpu_bytes", "dispatches", "candidate_instances", "sources_submitted")
        },
        "foliage_maxima": {
            "gpu_voxel_candidates": maximum("Renderer3D.foliage.gpu_voxel_candidates"),
            "gpu_voxel_sources": maximum("Renderer3D.foliage.gpu_voxel_sources"),
            "gpu_shadow_dispatches": maximum("Renderer3D.foliage.gpu_shadow_dispatches"),
            "gpu_bytes": maximum("Renderer3D.foliage.gpu_bytes"),
            "ready_sources": maximum("Renderer3D.foliage.ready_sources"),
            "total_tiles": maximum("Renderer3D.foliage.total_tiles"),
            "uploaded_tiles": maximum("Renderer3D.foliage.uploaded_tiles"),
            "voxel_tiles": maximum("Renderer3D.foliage.voxel_tiles"),
            "aggregate_tiles": maximum("Renderer3D.foliage.aggregate_tiles"),
            "transition_tiles": maximum("Renderer3D.foliage.transition_tiles"),
            "represented_instances": maximum(
                "Renderer3D.foliage.represented_instances"),
            "atlas_gpu_bytes": maximum("Renderer3D.foliage.atlas_gpu_bytes"),
            "resident_bytes": maximum("Renderer3D.foliage.resident_bytes"),
            "cache_budget_bytes": maximum("Renderer3D.foliage.cache_budget_bytes"),
            "tile_budget_misses": maximum(
                "Renderer3D.foliage.tile_budget_misses"),
            "tile_evictions_this_presentation": maximum(
                "Renderer3D.foliage.tile_evictions_this_presentation"),
            "vegetation_cells": maximum("Terrain.region.vegetation_cells"),
            "active_terrain_tiles": maximum("Terrain.region.active_tiles"),
        },
    }


def recent_runtime_state(csv_path: Path, expects_canopy: bool) -> tuple[bool, bool]:
    with csv_path.open("rb") as source:
        offset = max(0, csv_path.stat().st_size - 128 * 1024)
        source.seek(offset)
        lines = source.read().decode(errors="replace").splitlines()
    if offset:
        lines = lines[1:]
    frames = collections.defaultdict(dict)
    moving = False
    for row in csv.DictReader(lines, fieldnames=("frame", "scope", "total_ms", "calls", "gauge")):
        if not (row.get("frame") or "").isdigit():
            continue
        scope = row.get("scope")
        moving = moving or scope == "Bench.orbit.moving"
        if scope in ("Terrain.region.initial_preparing", "Terrain.region.active_tiles",
                     "Renderer3D.foliage.ready_sources") and row.get("gauge"):
            frames[int(row["frame"])][scope] = float(row["gauge"])
    ready = any(v.get("Terrain.region.initial_preparing", 1) == 0 and
                v.get("Terrain.region.active_tiles", 0) > 0 and
                (not expects_canopy or v.get("Renderer3D.foliage.ready_sources", 0) > 0)
                for v in frames.values())
    return ready, moving


def runtime_window(pid: int, environment: dict[str, str]) -> str | None:
    found = subprocess.run(["xdotool", "search", "--all", "--onlyvisible", "--pid", str(pid)],
                           env=environment, text=True, capture_output=True, timeout=5)
    windows = found.stdout.split()
    return windows[0] if len(windows) == 1 else None


def omit_placement_categories(project: Path, binary: Path,
                              categories: list[str]) -> list[str]:
    """Prepare an explicitly reduced diagnostic workload in the private copy."""
    if not categories:
        return []
    source = project / "assets/terrain/palettes/alpine/alpine.json"
    palette = json.loads(source.read_text())
    omitted = []
    for name, placement in palette["placements"].items():
        if placement.get("category", "prop") in categories:
            placement["density"] = 0
            omitted.append(name)
    source.write_text(json.dumps(palette, indent=2) + "\n")
    manifest = source.with_name("alpine.asset.json")
    result = subprocess.run([str(binary.resolve()), "asset", "reimport",
                             str(manifest)], capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError("Diagnostic palette reimport failed: " +
                           result.stdout + result.stderr)
    return omitted


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path,
                        default=REPO / "build/linux-release/demi")
    parser.add_argument("--output", type=Path,
                        help="Explicit output prefix; defaults to a persistent per-user benchmark run")
    parser.add_argument("--width", type=int, default=1920)
    parser.add_argument("--height", type=int, default=1080)
    parser.add_argument("--seconds", type=int, default=30)
    parser.add_argument("--route", choices=("orbit", "turn"), default="orbit",
                        help="Turn route repeats FPS-style 360s in place and requires xdotool")
    parser.add_argument("--turn-seconds", type=float, default=2.0)
    parser.add_argument("--turn-pause", type=float, default=2.0)
    parser.add_argument("--eye-height", type=float,
                        help="Metres above terrain; default 35 for orbit, 1.8 for turn")
    parser.add_argument("--synchronized-start", action="store_true",
                        help="Hold the route at its origin until post-load warmup ends (needs xdotool)")
    parser.add_argument("--warmup-seconds", type=float, default=5.0,
                        help="Exclude this many seconds after the initial landscape/forest appears")
    parser.add_argument("--cache-mib", type=int, default=0,
                        help="0 keeps the engine's system-aware default")
    parser.add_argument("--voxels", choices=("on", "off"), default="on")
    parser.add_argument("--cache-directory", type=Path,
                        help="Retain application/driver caches here for matched warm runs; data/config stay private")
    parser.add_argument("--omit-category", action="append", default=[],
                        choices=("grass", "prop", "tree", "rock"),
                        help="Diagnostic only: omit a placement category in the private copy; repeatable")
    parser.add_argument("--screenshot", action="store_true",
                        help="Save a PNG once forest foliage is active (needs xdotool/import)")
    args = parser.parse_args()
    if not 1 <= args.width <= 65535 or not 1 <= args.height <= 65535:
        parser.error("Resolution must be between 1 and 65535")
    if args.seconds < 5:
        parser.error("Allow at least 5 seconds for the moving route")
    if not math.isfinite(args.warmup_seconds) or args.warmup_seconds < 0:
        parser.error("Warmup must be a finite nonnegative duration")

    if args.route == "turn":
        args.synchronized_start = True
    if not math.isfinite(args.turn_seconds) or args.turn_seconds <= 0:
        parser.error("Turn duration must be finite and positive")
    if not math.isfinite(args.turn_pause) or args.turn_pause < 0:
        parser.error("Turn pause must be finite and nonnegative")
    eye_height = args.eye_height if args.eye_height is not None else (1.8 if args.route == "turn" else 35)
    if not math.isfinite(eye_height) or eye_height <= 0:
        parser.error("Eye height must be finite and positive")
    if args.synchronized_start and not shutil.which("xdotool"):
        parser.error("--synchronized-start requires xdotool")
    output = args.output.resolve() if args.output else create_output_prefix("foliage-" + args.route)
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.with_suffix(".csv").exists():
        parser.error("Output already exists; choose a fresh stem")

    record_context(output, REPO, args.binary, vars(args))
    print("Artifacts:", output.parent, flush=True)
    with record_failures(output):
        with tempfile.TemporaryDirectory(prefix="demi-foliage-orbit-") as temp:
            scratch = Path(temp)
            project = scratch / "project"
            subprocess.run(["cp", "-a", "--reflink=auto",
                            str(REPO / "examples/terrain_3d"), str(project)],
                           check=True)
            project_file = project / "demi.project.json"
            document = json.loads(project_file.read_text())
            document["package_registry"] = str(REPO / "packages")
            document["display"] = {"vsync": True}
            project_file.write_text(json.dumps(document, indent=2) + "\n")
            omitted = omit_placement_categories(project, args.binary,
                                                 args.omit_category)
            probe = (REPO / "scripts/probes/terrain_orbit_flight.lua").read_text()
            if omitted:
                label = "ALPINE DIAGNOSTIC · OMIT " + ", ".join(sorted(set(args.omit_category)))
                probe = probe.replace("ALPINE MOVING-CAMERA PROFILE", label)
            duration = args.seconds if args.synchronized_start else args.seconds + args.warmup_seconds
            probe = probe.replace("local Duration = 30", f"local Duration = {duration}")
            probe = probe.replace("local Height = 35", f"local Height = {eye_height}")
            if args.route == "turn":
                probe = probe.replace("local TurnInPlace = false", "local TurnInPlace = true")
                probe = probe.replace("local TurnSeconds = 2", f"local TurnSeconds = {args.turn_seconds}")
                probe = probe.replace("local PauseSeconds = 2", f"local PauseSeconds = {args.turn_pause}")
                probe = probe.replace("ALPINE MOVING-CAMERA PROFILE", "ALPINE FPS TURN PROFILE")
            if args.synchronized_start:
                probe = probe.replace("local WaitForProfiler = false", "local WaitForProfiler = true")
            (project / "scripts/alpine_flight.lua").write_text(probe)
            output.with_suffix(".probe.lua").write_text(probe)
            output.with_suffix(".project.json").write_text(project_file.read_text())

            environment = os.environ.copy()
            environment["SDL_VIDEODRIVER"] = "x11"
            environment["DEMI_FOLIAGE_VOXELS"] = "1" if args.voxels == "on" else "0"
            if args.cache_mib > 0:
                environment["DEMI_FOLIAGE_CACHE_MIB"] = str(args.cache_mib)
            cache_had_content = False
            for name in ("XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"):
                directory = scratch / name
                if name == "XDG_CACHE_HOME" and args.cache_directory:
                    directory = args.cache_directory.resolve()
                    cache_had_content = directory.exists() and any(directory.iterdir())
                directory.mkdir(parents=True, exist_ok=True)
                environment[name] = str(directory)

            command = [
                str(args.binary.resolve()), "run", "--project", str(project_file),
                "--window-size", f"{args.width}x{args.height}",
                "--profile-frames", str(output.with_suffix(".csv")),
                "--profile-report", str(output.with_suffix(".txt")),
            ]
            started = time.monotonic()
            csv_path = output.with_suffix(".csv")
            screenshot_path = output.with_suffix(".png")
            screenshot_saved = False
            with output.with_suffix(".log").open("w") as log:
                process = subprocess.Popen(command, env=environment, stdout=log,
                                            stderr=subprocess.STDOUT)
                ready_at = 0.0
                start_sent_at = 0.0
                start_confirmed = False
                expects_canopy = args.voxels == "on" and "tree" not in args.omit_category
                try:
                    while process.poll() is None:
                        elapsed = time.monotonic() - started
                        if elapsed > 900:
                            process.terminate()
                            process.wait(timeout=5)
                            raise TimeoutError("Moving foliage capture exceeded 900 seconds")
                        observe = ((args.synchronized_start and not start_confirmed) or
                                   (args.screenshot and not screenshot_saved))
                        if observe and csv_path.exists():
                            try:
                                ready, moving = recent_runtime_state(csv_path, expects_canopy)
                                now = time.monotonic()
                                if ready and ready_at == 0:
                                    ready_at = now
                                if start_sent_at and moving:
                                    start_confirmed = True
                                if args.synchronized_start and ready_at and not start_sent_at and now - ready_at >= args.warmup_seconds:
                                    window = runtime_window(process.pid, environment)
                                    if window:
                                        # SDL reads physical keyboard state. XTEST into
                                        # our focused window works where XSendEvent does not.
                                        subprocess.run(["xdotool", "windowactivate", "--sync", window,
                                                        "keydown", "F10", "sleep", "0.2", "keyup", "F10"],
                                                       env=environment, check=True, timeout=5)
                                        start_sent_at = now
                                if start_sent_at and not start_confirmed and now - start_sent_at > 15:
                                    raise RuntimeError("The runtime did not acknowledge the synchronized start")
                                if args.screenshot and not screenshot_saved and ready_at and now - ready_at > 1:
                                    window = runtime_window(process.pid, environment)
                                    if window:
                                        subprocess.run(["import", "-window", window, str(screenshot_path)],
                                                       env=environment, check=True)
                                        screenshot_saved = screenshot_path.exists()
                            except (OSError, ValueError, csv.Error, subprocess.SubprocessError) as capture_error:
                                print("Runtime observation pending:", capture_error, flush=True)
                        time.sleep(0.5)
                finally:
                    if process.poll() is None:
                        process.terminate()
                        try:
                            process.wait(timeout=5)
                        except subprocess.TimeoutExpired:
                            process.kill()
                            process.wait(timeout=5)
                if process.returncode:
                    raise RuntimeError(f"Runtime exited with status {process.returncode}; inspect " +
                                       str(output.with_suffix(".log")))

            frames: collections.defaultdict[int, dict[str, float]] = collections.defaultdict(dict)
            with output.with_suffix(".csv").open() as source:
                for row in csv.DictReader(source):
                    value = row.get("gauge") or row.get("total_ms") or "0"
                    frames[int(row["frame"])][row["scope"]] = float(value)
            report = {
                "binary": str(args.binary.resolve()),
                "width": args.width,
                "height": args.height,
                "requested_seconds": args.seconds,
                "synchronized_start": args.synchronized_start,
                "route": args.route,
                "eye_height": eye_height,
                "turn_seconds": args.turn_seconds,
                "turn_pause": args.turn_pause,
                "wall_seconds": time.monotonic() - started,
                "voxel_foliage": args.voxels,
                "diagnostic_omitted_categories": sorted(set(args.omit_category)),
                "diagnostic_omitted_placements": omitted,
                "cache_mib": args.cache_mib or "engine-default",
                "cache_directory": str(args.cache_directory.resolve()) if args.cache_directory else None,
                "cache_had_content": cache_had_content,
                "screenshot": str(screenshot_path) if screenshot_saved else None,
                **summarize(frames, args.warmup_seconds),
            }
            output.with_suffix(".json").write_text(json.dumps(report, indent=2) + "\n")
            if args.synchronized_start and report["warmup_origin"] != "synchronized-post-warmup":
                raise RuntimeError("The synchronized measurement marker is missing")
            if report["steady_movement"] is None:
                raise RuntimeError("No post-loading measurement frames; increase --seconds")
            expects_canopy = args.voxels == "on" and "tree" not in args.omit_category
            if expects_canopy and report["foliage_maxima"]["ready_sources"] <= 0:
                raise RuntimeError("The expected canopy never became ready; this is not a valid forest benchmark")
            print(json.dumps({
                "report": str(output.with_suffix(".json")),
                "resolution": [args.width, args.height],
                "steady_movement": report["steady_movement"],
                "moving_all": report["moving_all"],
                "moving_with_forest": report["moving_with_forest"],
                "foliage_maxima": report["foliage_maxima"],
            }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
