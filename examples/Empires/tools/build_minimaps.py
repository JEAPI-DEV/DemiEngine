"""Bake authoritative Lua map recipes into imported minimap textures.

One image replaces thousands of live HUD nodes on the enlarged maps. Moving
core markers remain live HUD nodes; the texture only contains terrain and oil.
"""
from pathlib import Path
import json
import math
import subprocess
import sys

import cairosvg

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "assets/minimaps"
COLORS = {"grass": (0.44, 0.62, 0.32), "forest": (0.20, 0.37, 0.19),
          "sand": (0.87, 0.72, 0.43), "snow": (0.70, 0.83, 0.89),
          "mountain": (0.49, 0.48, 0.45), "gold": (0.95, 0.74, 0.18),
          "farmland": (0.76, 0.57, 0.20), "bridge": (0.53, 0.41, 0.29)}


def main():
    engine = str(Path(sys.argv[1]).resolve())
    output = subprocess.run(["lua", "-"], cwd=ROOT.parents[1], text=True, capture_output=True, check=True, input='''
package.path = "examples/Empires/scripts/?.lua;" .. package.path
local Hex = require("empires.hex")
local Maps = require("empires.maps")
for _, definition in ipairs(Maps.definitions) do
    local map = Hex.map(definition.seed)
    print("MAP", map.seed, map.radius, map.theme)
    for _, tile in ipairs(map.tiles) do
        print(tile.q, tile.r, tile.kind, tile.level or 0)
    end
end
''').stdout
    maps = []
    for line in output.splitlines():
        fields = line.split("\t")
        if fields[0] == "MAP":
            maps.append({"seed": int(fields[1]), "radius": int(fields[2]), "theme": fields[3], "tiles": []})
        else:
            maps[-1]["tiles"].append((int(fields[0]), int(fields[1]), fields[2], int(fields[3])))
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for terrain in maps:
        scale = 544 / (2 * math.sqrt(3) * 1.6 * terrain["radius"])
        pieces = ['<svg xmlns="http://www.w3.org/2000/svg" width="576" height="512" viewBox="0 0 576 512">',
                  '<rect width="576" height="512" fill="#203b50"/>']
        oil = []
        for q, r, kind, level in terrain["tiles"]:
            x = 288 + math.sqrt(3) * 1.6 * (q + r / 2) * scale
            y = 256 + 2.4 * r * scale
            if kind in ("water", "oil_water"):
                if kind == "oil_water":
                    oil.append((x, y))
                continue
            color = COLORS[kind]
            if kind == "forest" and terrain["theme"] == "winter":
                color = (0.47, 0.64, 0.71)
            brightness = 0.88 + level * 0.065
            rgb = tuple(round(min(1, channel * brightness) * 255) for channel in color)
            points = " ".join(f"{x + math.cos(math.pi / 6 + index * math.tau / 6) * 1.59 * scale:.3f},"
                              f"{y + math.sin(math.pi / 6 + index * math.tau / 6) * 1.59 * scale:.3f}" for index in range(6))
            pieces.append(f'<polygon points="{points}" fill="rgb{rgb}"/>')
        for x, y in oil:
            pieces.append(f'<circle cx="{x:.3f}" cy="{y:.3f}" r="2.5" fill="#081319"/>')
        pieces.append('</svg>')
        svg = "\n".join(pieces)
        source = OUTPUT / (str(terrain["seed"]) + ".png")
        source.with_suffix(".svg").write_text(svg + "\n")
        cairosvg.svg2png(bytestring=svg.encode(), write_to=str(source), output_width=1152, output_height=1024)
        manifest = ROOT / "assets/empires/minimaps" / source.stem / (source.stem + ".asset.json")
        if manifest.exists():
            document = json.loads(manifest.read_text())
            (manifest.parent / document["source"]).write_bytes(source.read_bytes())
            subprocess.run([engine, "asset", "reimport", str(manifest)], check=True)
        else:
            subprocess.run([engine, "asset", "import", str(source), "--project", str(ROOT),
                            "--id", "asset://empires/minimaps/" + source.stem], check=True)


if __name__ == "__main__":
    main()
