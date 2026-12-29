"""Copy selected supplied models without modifying them, then use AssetImporter.

Usage: python tools/prepare_art.py /path/to/mini_empires /path/to/demi
The emitted Lua table records measured glTF bounds, so every model fits a tile
without silently assuming that unrelated exports use the same physical units.
"""
import itertools
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
SELECTION = {
    "core": "core_v1", "house": "house_v1", "farm": "farm_v1",
    "gold_mine": "gold_mine_v1", "oil_pump": "oil_pump_v1",
    "training_camp": "training_camp_v1", "vehicle_factory": "vehicle_factory_v1",
    "turret": "turret_v1", "wall": "wall_v1", "hospital": "hospital_v1",
    "harbor": "harbor_v1", "tank": "light_tank_v1", "gunboat": "speedboat_v1",
    "oil_rig": "oil_rig_v1",
    "builder_boat": "builder_boat_v1",
}


def import_model(engine, source, name, meters_per_unit=1.0):
    manifest = ROOT / "assets" / "empires" / name / (source.stem + ".asset.json")
    if manifest.exists():
        document = json.loads(manifest.read_text())
        document["settings"]["model_import"]["meters_per_unit"] = meters_per_unit
        manifest.write_text(json.dumps(document, indent=2) + "\n")
        target = manifest.parent / document["source"]
        if source.resolve() != target.resolve():
            shutil.copyfile(source, target)
        subprocess.run([engine, "asset", "reimport", str(manifest)], check=True)
    else:
        subprocess.run([engine, "asset", "import", str(source), "--project", str(ROOT),
                        "--id", "asset://empires/" + name, "--preset", "static_prop",
                        "--meters-per-unit", str(meters_per_unit)], check=True)


def bounds(path):
    data = path.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    document = json.loads(data[20:20 + size])
    points = []

    def visit(index, parent):
        node = document["nodes"][index]
        if "matrix" in node:
            local = np.array(node["matrix"]).reshape((4, 4), order="F")
        else:
            x, y, z, w = node.get("rotation", [0, 0, 0, 1])
            rotation = np.array([
                [1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)],
            ])
            local = np.eye(4)
            local[:3, :3] = rotation @ np.diag(node.get("scale", [1, 1, 1]))
            local[:3, 3] = node.get("translation", [0, 0, 0])
        world = parent @ local
        if "mesh" in node:
            for primitive in document["meshes"][node["mesh"]]["primitives"]:
                accessor = document["accessors"][primitive["attributes"]["POSITION"]]
                for corner in itertools.product(*zip(accessor["min"], accessor["max"])):
                    points.append((world @ np.array([*corner, 1]))[:3])
        for child in node.get("children", []):
            visit(child, world)

    for root in document["scenes"][document.get("scene", 0)]["nodes"]:
        visit(root, np.eye(4))
    return np.min(points, axis=0), np.max(points, axis=0)


def main():
    source, engine = Path(sys.argv[1]), str(Path(sys.argv[2]).resolve())
    lines = ["-- Measured by tools/prepare_art.py; supplied GLBs remain unmodified.", "return {"]
    for name, original in SELECTION.items():
        folder = ROOT / "assets" / "models" / name
        folder.mkdir(parents=True, exist_ok=True)
        target = folder / (name + ".glb")
        shutil.copyfile(source / (original + ".glb"), target)
        minimum, maximum = bounds(target)
        extent = maximum - minimum
        scale = 2.25 / max(extent[0], extent[2])
        center = (minimum + maximum) / 2
        lines.append('    %s = {scale = %.7f, offset = {%.7f, %.7f, %.7f}, size = {%.7f, %.7f, %.7f}},' % (
            name, scale * 1000, -center[0] * scale, -minimum[1] * scale, -center[2] * scale,
            extent[0] * scale, extent[1] * scale, extent[2] * scale))
        # These supplied exports use millimeters. Let the importer own unit
        # conversion, keeping runtime transforms in ordinary engine meters.
        import_model(engine, target, name, 0.001)
    lines.append("}")
    (ROOT / "scripts" / "empires" / "art.lua").write_text("\n".join(lines) + "\n")
    for tile in sorted((ROOT / "assets" / "models" / "tiles").glob("*.glb")):
        import_model(engine, tile, "tiles/" + tile.stem)
    for prop in sorted((ROOT / "assets" / "models" / "props").glob("*.glb")):
        import_model(engine, prop, prop.stem)
        if prop.stem in ("builder", "gunner"):
            manifest = ROOT / "assets" / "empires" / prop.stem / (prop.stem + ".asset.json")
            document = json.loads(manifest.read_text())
            document["settings"]["model_import"]["import_animations"] = True
            document["settings"]["model_import"]["preset"] = "animated_character"
            manifest.write_text(json.dumps(document, indent=2) + "\n")
            subprocess.run([engine, "asset", "reimport", str(manifest)], check=True)


if __name__ == "__main__":
    main()
