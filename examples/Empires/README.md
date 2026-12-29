# Empires

A Mini Empires-inspired strategy probe for DemiEngine's experimental 3D presentation,
Lua gameplay, model import, JSON HUD and encrypted dedicated servers. It uses original
Blender tiles/characters and the supplied miniature buildings and vehicles. It does
not include Roblox assets, music, accounts, cosmetics or monetization.

## Play

From the repository root:

```sh
./build/linux-release/demi run --project examples/Empires
```

Choose **SKIRMISH → PLAY VS AI**. The project requests a 2560×1440 window; it can
be resized or maximized. Use the Release binary for normal play.

- Left click an actor to select it, then left click terrain to move or an enemy to attack.
  Hold and drag left to box-select friendly troops; every selected troop gets a yellow ring.
  Move/attack clicks show a brief blue destination spot; green ribbons show AI walking routes.
  An explicit attack focuses that enemy until it is destroyed or you issue another order.
  Without an assigned target, weapons attack the nearest enemy within range, including
  both troops and buildings. AI assault orders choose nearby reachable enemies.
- Right press cancels selection, placement and the Build menu. Hold and drag right to pan
  the camera. Escape and Z also cancel.
- Build cards dim and disable when you cannot afford them, and brighten as your coins recover.
- Mouse wheel zooms smoothly between the close battlefield view and a nearly top-down overview.
  Q/E also zoom; WASD pans; H returns to your Core; T selects your army; X stops a selected unit.
- The Core recruits Builders, Camps train individual Gunners, Factories produce Tanks,
  and Harbors produce patrol boats and Builder Boats. Production takes time and reserves population.
- Farms and Oil Pumps need marked farmland, Gold Mines need gold deposits, and Oil Rigs
  need offshore oil circles. Nearby available Builders automatically walk to land blueprints;
  Builder Boats construct naval blueprints. Builders stand beside their assigned structure
  and animate hammering from separate positions. Available Builders within four hexes
  join automatically; each working Builder adds construction speed. Stop or
  move orders pause that Builder's work while colleagues continue. Select a Builder and click an unfinished friendly
  structure to resume. Ordinary terrain is not an income site.
- Houses increase population. A Core's weak defensive laser can stop one or two Gunners;
  a larger army can overcome it. Destroy the opposing Cores to win.
- Multiple actors can occupy a hex. Their separate identities, health and orders are retained;
  presentation spreads them into a formation. Forests, mountains and buildings block routes.
- Troops can climb or descend one half-metre terrace at a time. Larger cliffs block that
  edge, so troops must find a ramp. Models, construction sites and picking follow the actual height.

Choose a map on the solo page or before creating a multiplayer room:

| Map | Players | Terrain |
| --- | ---: | --- |
| Verdant Frontier | 6 | An irregular green continent with bays and inland terraces |
| Frostbound Heights | 6 | A snowy crescent, sheltered sea and satellite islands |
| Twin Shores | 6 | Two long islands joined by three raised wooden crossings |
| Crosswind Isles | 6 | Six outer islands connected to a central hub |
| Dune Bastion | 6 | A desert plateau above a green coastal delta |

The host's map choice is validated by the server and carried in snapshots. Terrain is
regenerated deterministically from the shared map identity on every client.
The layouts now contain about 2.5 times their previous land area, with wider spacing
between starting regions. Tile, unit and building sizes are unchanged. Overview zoom
fits the land bounds rather than the surrounding water grid.
Oil points are small black markers in open water, at least three hexes from land
or a crossing. Boats pass beneath raised bridges at water height. Buildings cannot
occupy a bridge. Solo play offers 2/4/6 empires and defaults to six; empty multiplayer
seats become AI when the host starts a six-seat room.

Population starts at 5. Completed Houses add 5 each, with at most 8 Houses and a
maximum of 45 units. Queued recruits reserve population immediately. Building
caps live in the shared catalog and count unfinished blueprints as well as completed
structures; capped build cards show owned/limit and disable when full. The current
roster uses Hospitals 2, Camps 5, Harbors 3, Factories 4, Turrets 16 and Walls 100.
Houses use the user's custom 8/45 rule rather than the original six-House cap.
The verified caps for Helipads, mines, Gates, Air Defense and Missile Defense are
recorded in `Catalog.build_limits`; those types are not yet part of this roster.

## Encrypted multiplayer

Create a local development certificate once, then start the server in another terminal:

```sh
examples/Empires-Server-Node/tests/generate-dev-certs.sh
./build/linux-release/demi serve --project examples/Empires-Server-Node
```

Start the client with the trusted public certificate:

```sh
EMPIRE_TRUST="$PWD/examples/Empires-Server-Node/certs/server.crt" \
  ./build/linux-release/demi run --project examples/Empires
```

Use **SERVERS / CUSTOM**, connect to `127.0.0.1:39430`, choose the destination node,
create or join a room, and let its host start. Empty seats are AI-controlled.
All lobby, gameplay and node traffic uses verified TLS. There is no plaintext fallback.
The client never needs the server's private key.

See [the server README](../Empires-Server-Node/README.md) for seed/leaf routing,
operator settings and integration tests.

## Art workflow

The checked-in assets are sufficient to run the game. Regeneration is optional:

```sh
blender --background --factory-startup --python examples/Empires/tools/build_tiles.py
blender --background --factory-startup --python examples/Empires/tools/build_props.py
python examples/Empires/tools/prepare_art.py /path/to/mini_empires ./build/linux-release/demi
lua examples/Empires/tools/build_prefabs.lua
blender --background --factory-startup --python examples/Empires/tools/render_icons.py
python examples/Empires/tools/build_hud.py
python examples/Empires/tools/build_ui_icons.py build/linux-release/demi
python examples/Empires/tools/build_minimaps.py build/linux-release/demi
```

`prepare_art.py` needs NumPy; `build_ui_icons.py` needs CairoSVG. SVG toolbar symbols
are original source artwork; model thumbnails are rendered at 384 pixels in Blender.
The importer preserves the supplied GLB bytes, uses the shared
AssetImporter, records measured bounds and imports the supplied millimeter exports
with `meters_per_unit: 0.001`. Builders and Gunners contain Blender-authored `Idle`
and `Walk` skeletal clips; Builders also have a hammer and a `Build` clip.
The forest GLB includes its own trees, rather than only
a ground tile. Blender source files live beside the authored model exports.
Land tiles have beveled colored caps and distinct stone foundations; sand keeps
sandy sides. Forest tiles contain twelve layered pines. The runtime imports these
meshes and positions them; it does not generate hex geometry as a shortcut.
The colored cap and stone body share the same outer footprint, with a thin 2.5 cm
bevel instead of an overhanging shelf. Bridge decks meet same-height landings;
ramps start behind those landings. Regenerate the baked minimap textures whenever
map recipes change; live core markers are separate HUD nodes.

Reimport modified assets through `demi asset reimport <manifest>`; runtime-derived
payloads under `generated/` are not source. Model icons are Blender renders imported
as ordinary textures. Roboto is reused under the included OFL license.

Static imported terrain uses small spatial instance batches. The declared startup
asset group batches loading for the match's models and HUD resources. See
[the qualification record](../../docs/empires-multiplayer-probe.md#movement-feedback-rendering-cost-and-startup-2026-12-29)
for CPU/GPU timings, loading measurements, screenshots and remaining limits.

## Verification and scope

```sh
lua examples/Empires-Server-Node/tests/rules.lua
DEMI_HEADLESS=1 ./build/linux-release/demi test linux --project examples/Empires --timeout 60
python examples/Empires-Server-Node/tests/run_cluster_test.py
```

The native tests exercise real HUD input, picking, construction, queued production,
walking/build clips, height interpolation, map switching, raised-tile picking,
camera tilt, cancellation and the maximum snapshot budget. The cluster runner
also exercises the native lobby against a real server.

This probe has five maps, up to six players and 45 units per player, and a small
representative roster. Full snapshots use multiple bounded TLS messages and become
visible only after a complete tick has arrived; the old arbitrary 24-building ceiling
has been removed. The wire bound follows finite map space plus the maximum units,
independently of building balance caps. Matches are in memory;
players join before a match starts. There is no persistence, ranked matchmaking,
fog-of-war mode or complete reference-game tech tree. Numerical balance is custom.
Linux Vulkan/desktop and headless behavior are qualified; Android shipping is not.
