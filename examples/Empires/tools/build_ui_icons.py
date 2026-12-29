"""Original scalable HUD symbols, rasterized through CairoSVG and AssetImporter."""
from pathlib import Path
import json
import subprocess
import sys

import cairosvg

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "assets" / "ui_icons"
SYMBOLS = {
    "coin": '<circle cx="24" cy="24" r="18" fill="#ebbd28" stroke="#fff19b" stroke-width="3"/><circle cx="24" cy="24" r="12" stroke="#ba8519" stroke-width="2"/><path d="M24 15v18M29 18h-7a4 4 0 000 8h4a4 4 0 010 8h-8" stroke="#fff3a7" stroke-width="3"/>',
    "people": '<circle cx="24" cy="12" r="5" fill="currentColor"/><circle cx="10" cy="15" r="4" fill="currentColor"/><circle cx="38" cy="15" r="4" fill="currentColor"/><path d="M17 38V25a7 7 0 0114 0v13M5 38V26a5 5 0 0110 0v12M33 38V26a5 5 0 0110 0v12" stroke-width="7"/>',
    "home": '<path d="M5 23L24 7l19 16M11 22v20h26V22M20 42V29h9v13" stroke-width="4"/>',
    "army": '<path d="M10 15l6-8 7 8v5H10zM27 15l6-8 7 8v5H27z" fill="currentColor"/><path d="M11 39V27h11v12M28 39V27h11v12" stroke-width="7"/>',
    "cancel": '<path d="M12 12l24 24M36 12L12 36" stroke-width="5"/>',
    "stop": '<path d="M17 6h14l11 11v14L31 42H17L6 31V17z" stroke-width="3"/><rect x="17" y="17" width="14" height="14" rx="1" fill="currentColor" stroke="none"/>',
    "construction": '<path d="M7 29L22 16l15 13M12 27v15h20V27M30 7l6-3 9 10-6 6-7-8-7 6M28 17L13 34" stroke-width="4"/>',
    "book": '<path d="M24 12C16 5 8 7 4 9v30c7-3 14-2 20 3 6-5 13-6 20-3V9c-6-3-13-3-20 3v30M10 15l8 2M10 23l8 2M30 17l8-2M30 25l8-2" stroke-width="3"/>',
    "exit": '<path d="M25 7H8v34h17M24 24h19M35 16l8 8-8 8" stroke-width="4"/>',
    "attack": '<path d="M8 40L38 10l5-4-1 7-30 30M10 28l10 10M8 8l31 31M6 6l7 1-1 6M29 38l9-9" stroke-width="3.5"/>',
    "range": '<circle cx="24" cy="24" r="16" stroke-width="3"/><circle cx="24" cy="24" r="7" stroke-width="3"/><path d="M24 2v12M24 34v12M2 24h12M34 24h12" stroke-width="3"/>',
    "hex": '<path d="M24 1L44 12v24L24 47 4 36V12z" fill="white" stroke="none"/>',
}


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    engine = str(Path(sys.argv[1]).resolve())
    for name, drawing in SYMBOLS.items():
        svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48" viewBox="0 0 48 48">'
               '<g color="#eeeeee" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">'
               + drawing + '</g></svg>')
        (OUTPUT / (name + ".svg")).write_text(svg + "\n")
        png = OUTPUT / (name + ".png")
        cairosvg.svg2png(bytestring=svg.encode(), write_to=str(png), output_width=192, output_height=192)
        manifest = ROOT / "assets/empires/ui_icons" / name / (name + ".asset.json")
        if manifest.exists():
            document = json.loads(manifest.read_text())
            (manifest.parent / document["source"]).write_bytes(png.read_bytes())
            subprocess.run([engine, "asset", "reimport", str(manifest)], check=True)
        else:
            subprocess.run([engine, "asset", "import", str(png), "--project", str(ROOT),
                            "--id", "asset://empires/ui_icons/" + name], check=True)


if __name__ == "__main__":
    main()
