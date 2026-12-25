import collections
import importlib.util
from pathlib import Path
import unittest
import sys
import tempfile
from unittest.mock import patch

SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"
sys.path.insert(0, str(SCRIPTS))
import benchmark_artifacts as ARTIFACTS


SPEC = importlib.util.spec_from_file_location(
    "profile_foliage_orbit",
    Path(__file__).resolve().parents[1] / "scripts/profile_foliage_orbit.py",
)
ORBIT = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ORBIT)


class MeasurementWindowTests(unittest.TestCase):
    def frames(self, canopy=True):
        frames = collections.defaultdict(dict)
        for frame in range(100):
            frames[frame] = {
                "Frame.interval": 100.0,
                "Frame.total": 90.0,
                "Bench.orbit.moving": 0.0,
                "Terrain.region.initial_preparing": float(frame < 10),
                "Terrain.region.active_tiles": float(frame >= 10),
                "Renderer3D.foliage.ready_sources": float(canopy and frame >= 10),
            }
        return frames

    def test_loading_interval_does_not_consume_warmup(self):
        frames = self.frames()
        frames[10]["Frame.interval"] = 20000.0
        report = ORBIT.summarize(frames, warmup_seconds=5)
        self.assertEqual(report["ready_frame"], 10)
        self.assertEqual(report["measurement_start_frame"], 61)
        self.assertEqual(report["steady_movement"]["frames"], 39)
        self.assertEqual(report["steady_movement"]["frame_interval_ms_max"], 100)

    def test_later_stalls_and_collision_waits_are_retained(self):
        frames = self.frames()
        frames[80]["Frame.interval"] = 500
        frames[85].pop("Bench.orbit.moving")
        frames[85]["Bench.orbit.waiting_collision"] = 0
        frames[90]["Terrain.region.initial_preparing"] = 1
        frames[90]["Frame.interval"] = 700
        report = ORBIT.summarize(frames, warmup_seconds=5)
        measured = report["steady_movement"]
        self.assertEqual(measured["frames"], 39)
        self.assertEqual(measured["waiting_collision_frames"], 1)
        self.assertEqual(measured["frame_interval_ms_p99"], 700)
        self.assertEqual(measured["hitches"]["100.0"]["frames"], 2)

    def test_synchronized_marker_pins_route_start(self):
        frames = self.frames()
        frames[65]["Bench.orbit.measurement_start"] = 0
        frames[65]["Frame.interval"] = 20000
        report = ORBIT.summarize(frames, warmup_seconds=5)
        self.assertEqual(report["warmup_origin"], "synchronized-post-warmup")
        self.assertEqual(report["measurement_start_frame"], 66)
        self.assertEqual(report["steady_movement"]["frame_interval_ms_max"], 100)

    def test_early_synchronized_start_is_rejected(self):
        frames = self.frames()
        frames[20]["Bench.orbit.measurement_start"] = 0
        with self.assertRaises(RuntimeError):
            ORBIT.summarize(frames, warmup_seconds=5)

    def test_turn_intervals_use_the_preceding_frames_phase(self):
        frames = self.frames()
        frames[65]["Bench.orbit.measurement_start"] = 0
        frames[70]["Bench.turn.active"] = 0
        frames[70]["Bench.turn.pass.1"] = 0
        frames[71]["Frame.interval"] = 500
        frames[71]["Bench.turn.rest"] = 0
        frames[71]["Bench.turn.pass.2"] = 0
        report = ORBIT.summarize(frames, warmup_seconds=5)
        self.assertEqual(report["turning"]["frame_interval_ms_max"], 500)
        self.assertEqual(report["turn_passes"][0]["pass"], 1)
        self.assertEqual(report["turn_passes"][0]["frame_interval_ms_max"], 500)
        self.assertEqual(report["turn_rest"]["frame_interval_ms_max"], 100)

    def test_terrain_only_diagnostics_have_a_measurement_window(self):
        report = ORBIT.summarize(self.frames(canopy=False), warmup_seconds=5)
        self.assertEqual(report["warmup_origin"], "first-ready-terrain")
        self.assertEqual(report["measurement_start_frame"], 61)


class ArtifactPersistenceTests(unittest.TestCase):
    def test_default_run_uses_the_configured_state_directory(self):
        with tempfile.TemporaryDirectory() as fixture:
            state = Path(fixture) / "state"
            with patch.dict("os.environ", {"XDG_STATE_HOME": str(state)}):
                first = ARTIFACTS.create_output_prefix("foliage-turn")
                second = ARTIFACTS.create_output_prefix("foliage-turn")
            self.assertEqual(first.parent.parent, state / "demi-engine/benchmarks")
            self.assertNotEqual(first, second)
            self.assertTrue(first.parent.is_dir())

    def test_relative_xdg_state_does_not_redirect_evidence_into_the_worktree(self):
        with patch.dict("os.environ", {"XDG_STATE_HOME": "relative-state"}):
            self.assertEqual(ARTIFACTS.artifact_root(),
                             Path.home() / ".local/state/demi-engine/benchmarks")

    def test_controller_failure_is_saved_without_a_successful_runtime(self):
        with tempfile.TemporaryDirectory() as fixture:
            output = Path(fixture) / "profile"
            with self.assertRaises(RuntimeError):
                with ARTIFACTS.record_failures(output):
                    raise RuntimeError("Intentional launch failure")
            self.assertIn("Intentional launch failure",
                          output.with_suffix(".failure.log").read_text())


if __name__ == "__main__":
    unittest.main()
