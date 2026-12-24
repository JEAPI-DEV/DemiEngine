#!/usr/bin/env python3
"""Profile a moving, rotating camera over the Alpine region.

Copies examples/terrain_3d into a private directory, installs
scripts/probes/terrain_orbit_flight.lua, runs the requested resolution, and
summarizes the per-frame FPS curve and subsystem scopes from the profile CSV.
The source project and user state are not modified.
"""

from __future__ import annotations

import argparse
import collections
import csv
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

REPO = Path(__file__).resolve().parents[1]


def percentile(sorted_values: list[float], fraction: float) -> float:
    if not sorted_values:
        return 0.0
    index = min(len(sorted_values) - 1,
                 max(0, int(round((len(sorted_values) - 1) * fraction))))
    return sorted_values[index]


def summarize(frame_rows: collections.defaultdict[int, dict[str, float]]) -> dict:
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
            "fps_median": statistics.median(fps),
            "fps_p5": percentile(fps, 0.05),
            "fps_min": fps[0],
            "frame_interval_ms_median": statistics.median(intervals),
            "frame_interval_ms_p95": percentile(intervals, 0.95),
            "frame_total_ms_median": statistics.median(totals),
            "frame_total_ms_p95": percentile(totals, 0.95),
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

    return {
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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path,
                        default=REPO / "build/linux-release/demi")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--width", type=int, default=1920)
    parser.add_argument("--height", type=int, default=1080)
    parser.add_argument("--seconds", type=int, default=30)
    parser.add_argument("--cache-mib", type=int, default=0,
                        help="0 keeps the engine's system-aware default")
    parser.add_argument("--voxels", choices=("on", "off"), default="on")
    parser.add_argument("--screenshot", action="store_true",
                        help="Save a PNG once forest foliage is active (needs xdotool/import)")
    args = parser.parse_args()
    if not 1 <= args.width <= 65535 or not 1 <= args.height <= 65535:
        parser.error("Resolution must be between 1 and 65535")
    if args.seconds < 5:
        parser.error("Allow at least 5 seconds for the moving route")

    output = args.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.with_suffix(".csv").exists():
        parser.error("Output already exists; choose a fresh stem")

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
        probe = (REPO / "scripts/probes/terrain_orbit_flight.lua").read_text()
        probe = probe.replace("local Duration = 30",
                              f"local Duration = {args.seconds}")
        (project / "scripts/alpine_flight.lua").write_text(probe)

        environment = os.environ.copy()
        environment["SDL_VIDEODRIVER"] = "x11"
        environment["DEMI_FOLIAGE_VOXELS"] = "1" if args.voxels == "on" else "0"
        if args.cache_mib > 0:
            environment["DEMI_FOLIAGE_CACHE_MIB"] = str(args.cache_mib)
        for name in ("XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"):
            directory = scratch / name
            directory.mkdir()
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
            while process.poll() is None:
                elapsed = time.monotonic() - started
                if elapsed > 900:
                    process.terminate()
                    process.wait(timeout=5)
                    raise TimeoutError("Moving foliage capture exceeded 900 seconds")
                if args.screenshot and not screenshot_saved and csv_path.exists():
                    try:
                        with csv_path.open("rb") as source:
                            offset = max(0, csv_path.stat().st_size - 128 * 1024)
                            source.seek(offset)
                            lines = source.read().decode(errors="replace").splitlines()
                        if offset:
                            lines = lines[1:]
                        rows = csv.DictReader(lines, fieldnames=(
                            "frame", "scope", "total_ms", "calls", "gauge"))
                        for row in rows:
                            if (row.get("scope") == "Renderer3D.foliage.ready_sources"
                                    and row.get("gauge")
                                    and float(row["gauge"]) > 20.0):
                                if ready_at == 0.0:
                                    ready_at = time.monotonic()
                                break
                        if ready_at and time.monotonic() - ready_at > 1.0:
                            found = subprocess.run(
                                ["xdotool", "search", "--all", "--onlyvisible",
                                 "--pid", str(process.pid)],
                                env=environment, text=True, capture_output=True)
                            windows = [w for w in found.stdout.split() if w]
                            if len(windows) == 1:
                                subprocess.run(
                                    ["import", "-window", windows[0],
                                     str(screenshot_path)],
                                    env=environment, check=True)
                                screenshot_saved = screenshot_path.exists()
                    except (OSError, ValueError, csv.Error, subprocess.SubprocessError) as capture_error:
                        print("Runtime screenshot pending:", capture_error, flush=True)
                time.sleep(0.5)
            if process.returncode:
                raise RuntimeError("Runtime exited unsuccessfully; inspect " +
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
            "wall_seconds": time.monotonic() - started,
            "voxel_foliage": args.voxels,
            "cache_mib": args.cache_mib or "engine-default",
            "screenshot": str(screenshot_path) if screenshot_saved else None,
            **summarize(frames),
        }
        output.with_suffix(".json").write_text(json.dumps(report, indent=2) + "\n")
        print(json.dumps({
            "report": str(output.with_suffix(".json")),
            "resolution": [args.width, args.height],
            "moving_all": report["moving_all"],
            "moving_with_forest": report["moving_with_forest"],
            "foliage_maxima": report["foliage_maxima"],
        }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
