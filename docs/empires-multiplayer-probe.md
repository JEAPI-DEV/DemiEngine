# Empires multiplayer and presentation probe

This work adds the previously referenced but absent `examples/Empires` and
`examples/Empires-Server-Node` projects. Public operation and authoring guidance
is maintained in the website's `multiplayer-servers-and-federation` page and the
example READMEs. This record keeps implementation ownership and qualification.

## Reference and scope

The primary visual/interaction reference is the user's screenshot collection at
`/home/jeapi/Desktop/Private-Code-Projects/DEMI_EMPIRES_SCEENSHOTS/`, especially
18-34-36 (Core production), 18-35-28 (categorized Build menu), 18-40-35 (movement
and selection details), and 18-45-14 (Builder Boat/naval construction). Earlier
public imagery showed an older HUD; it was superseded by these supplied images.
The current layout follows the top-center counters/players, bottom-left minimap,
bottom-center selection details/production, and right-side categorized Build menu.
Roblox artwork, avatars, music and service features are not copied into the game.

The mechanics reference also includes the creator's changelogs:

- https://devforum.roblox.com/t/mini-empires-v071-changelog/3151929
- https://devforum.roblox.com/t/mini-empires-v0100-changelog/4708015
- https://sites.google.com/view/miniempiresinformation/how-to-play/economy

The user clarified single soldiers, shared-hex formations, timed production at
Core/Camp/Factory, designated income sites, continuous movement/walking, right-click
cancellation, obstacle routing and weak Core laser defense. These are explicit
rules in the shared Lua simulation; numerical balance is custom. Initial empires
have a Core and one Builder, with no free starting soldiers or tanks.

This is a compact engine probe: five distinct map silhouettes, up to six players,
a representative roster, a 45-unit population ceiling and in-memory matches.
It does not establish a complete reference-game tech tree, persistence, accounts,
fog-of-war modes, Internet matchmaking, or Android shipping qualification.

## Owners and workflow

- `scripts/empires/hex.lua`, `maps.lua`, `catalog.lua`, `simulation.lua`, `construction.lua`, `ai.lua`, `snapshots.lua` own pure
  deterministic rules. Their server copies must remain byte-identical.
- `formation.lua` spreads separate actors within a shared hex for presentation;
  it never merges IDs, costs, health or orders. Continuous authoritative positions
  and interpolated/animated presentation remain separate.
- `view.lua` uses imported models, prefabs, native animation components, camera
  projection, and ordinary mesh effects. Client selection follows visible formation
  positions and model bounds, not only the logical cell center.
- The client controller handles HUD actions, left-click selection/orders and
  unified right-click/Escape/Z cancellation. No placed-unit authoring command exists.
- `lobbies.lua` owns seats, production commands, host start authority and AI takeover.
  `gateway.lua` owns verified-TLS routing, directory reports and assigned identities.
- Node federation is a bounded seed/leaf hub. Gameplay is proxied through the
  connected gateway and seed; the implementation does not use DTLS or a second
  gameplay port. The old website description of that design was replaced.

The supplied model source directory is `/home/jeapi/Desktop/exo/mini_empires`.
Selected GLBs are preserved and imported with the existing AssetImporter. Their
millimeter units are declared as `meters_per_unit: 0.001`; runtime transforms use
ordinary scales. This corrected the visibly white Core caused by tiny runtime
scales in the first import attempt. The original source bytes are retained.

Hexes are Blender-authored GLBs, not runtime-generated polygon meshes. Removing
an erroneous 30-degree rotation aligned their pointy tops with the axial grid.
The forest GLB now includes trees. Builders and individual Gunners have Blender
skeletal `Idle`/`Walk` clips, with a separate hammering `Build` clip for Builders.
Construction assigns distinct reachable positions around the structure. Available
Builders within four hexes join automatically; each living worker actually
hammering contributes one progress step per simulation tick. Stop/move orders
pause that worker while colleagues continue; an explicit construction order
resumes the selected Builder. Work slots are bounded by reachable neighboring
cells (two land positions per side, one for larger Builder Boats). Builders
face the site while hammering and return to their logical cell after completion.
Source `.blend` files and reproducible export scripts
remain outside generated/build directories. Runtime-derived assets stay ignored.

## Engine changes

### TLS output backpressure

`TlsMessaging` previously accepted an unbounded queue of outgoing snapshots.
It now limits pending framed output to 1 MiB per connection, while retaining the
64 KiB frame limit. `send` returns false on overflow; the examples disconnect
stalled recipients or a stalled upstream. A native regression fills both client
and server queues, rejects overflow, drains maximum-sized frames, then verifies
capacity recovery. No cryptographic primitive or certificate policy was weakened.

### Vulkan allocation failure during resize

The user's move/maximize crash was reproduced in NVIDIA's Vulkan path. The system
had an 8 GiB RTX 3070 Ti Laptop GPU and an existing `llama-server` using about
7270 MiB. A larger MSAA attachment failed with `VK_ERROR_OUT_OF_DEVICE_MEMORY`;
the pinned backend continued to framebuffer creation/resolve with a null attachment.
A controlled follow-up also exposed stale allocation handles being recycled twice
after a failed texture re-creation.

The maintained `apply_bgfx_vk_swapchain_allocation.cmake` patch:

- retires old GPU work before replacement;
- reclaims retired allocation caches and retries under device-memory pressure;
- progressively reduces actual swapchain MSAA if a retry still cannot fit;
- guards incomplete swapchains from acquisition/submission and permits a later retry;
- checks swapchain/framebuffer creation results;
- clears texture allocation ownership after recycling, and skips null allocations.

The patch is vendor-independent within Vulkan and applies through CMake. No
hand-edited build output, retained renderer leak or graphics-backend switch is part
of the fix. Extracted pinned-code regressions fail before the fix and pass afterward,
including allocation failure, retry, fallback, partial creation, ownership recycling,
idempotence and rejection of upstream source drift without partial writes.

## Qualification and retained evidence

All captures, logs and diagnostic source are persistent below:

`~/.local/state/demi-engine/benchmarks/empires/`

Key artifacts include:

- `native-crash-backtrace.log`: original Release resolve/barrier crash.
- `native-crash-debug.log`: Debug attachment allocation failure; this is diagnostic,
  not a performance result.
- `fixed-pressure-backtrace.log`: intermediate retry experiment exposing duplicate
  `vkFreeMemory`; superseded by the allocation ownership correction.
- `final-resize-validation.log` and `resize-pressure-result.json`: Release/Vulkan,
  controlled process holding roughly 7033 MiB, display movement and confirmed
  3840×2086 resize followed by recovery to 2560×1440. A requested 5000×2700 extent
  was not independently confirmed in the native resize log, so 5K pressure operation
  is not claimed. No invalid-attachment or invalid-memory-handle diagnostic remained.
- The known pre-existing device-layer warning
  `VUID-VkDeviceCreateInfo-ppEnabledLayerNames-12385` remains; the validation run is
  not described as globally warning-free.
- `hold_gpu.py`: bounded diagnostic allocation source; it affects only its own
  process. No existing model service was stopped by this work.
- `e2e-headless.log`: native HUD, picking, construction, queued production,
  movement/clips, cancellation and maximum snapshot-budget tests.
- `cluster-20261225-195212/`: standalone, native client lobby, seed/two-leaf routing,
  certificate-name/password/authority rejection and failed-node removal logs.
- `reference/`, `model-units-fixed.png`, `right-click-cancelled.png` and
  `build-catalogue.png`: intermediate visual evidence. Later captures supersede
  older sparse forests, solid team disks, three-person Gunner art and older HUDs.

Headless rules and native E2E checks are repeatable from the example READMEs.
The maximum-state test splits the six-player spatial envelope into pages below
60,000 bytes, including routing overhead, and publishes only complete ticks.
The protocol bound is not a
bandwidth or scalability guarantee for arbitrary games. No full repository green
gate, 165 Hz performance qualification, Windows qualification or Android device
result is implied by these focused checks.

### Focused gate result

The pure Lua rules currently pass 32 checks. Native client E2E passes ten
checks, with an eleventh enabled by the cluster runner for the real encrypted lobby.
The real standalone/seed/two-leaf matrix passes, including native client input.

Six of seven broader focused CTests pass. `demi-bgfx-renderer3d-tests` fails at
`tests/bgfx_renderer3d_tests.cpp:3249`, expecting a departed terrain owner's height
texture to appear immediately in `MeshUploadCapture::retiredTextures`. This uses
the Noop backend and a resource-capture fake, so it does not execute the new Vulkan
allocation path. The tested terrain-cache implementation and this assertion are
unchanged from HEAD. The existing GPU foliage handoff records the retained-cache
WIP; its retention behavior conflicts with this eager-retirement expectation.
The assertion has not been relaxed and the cache experiment has not been changed.
This is not a full-green renderer or repository gate.

### Earlier rendered check

`rendered-final.log` records eight passing visible Release/Vulkan E2E checks.
`core-laser-final.mp4` and `empires-core-laser.png` show the actual additive laser
and single-soldier model. The HUD marks this as an automated enemy-defense fixture:
it produces an enemy normally, then moves that enemy into firing range for the
check. Normal gameplay has no such teleport. Friendly-fire is rejected by the
shared rules. Unchanged movement targets no longer restart interpolation, so
arrival settles to Idle without a lingering walking cycle.

The cooperative-construction cluster matrix is retained in `cluster-20261226-175246/`, with the
then-ninth native client test covering the verified-TLS lobby. The game sources,
project validation and whitespace checks pass; the broader terrain-cache assertion
listed above remains separate and unresolved.

### Builder construction follow-up

`rendered-construction.log`, `builder-construction.mp4` and its numbered frames
retain the Release/Vulkan construction check. The selected Builder stands at the
edge of the translucent Farm blueprint, faces it and swings the imported hammer.
The native test checks the actual `AnimationPlayer3D` clip and distance to the
structure. The pure rules additionally cover paused work, explicit resumption,
and loss of the worker. The latest encrypted cluster matrix above includes the
same five shared modules and construction snapshot fields.

### Cooperative construction and target selection

Worker jobs are the single source of crew membership. Wire snapshots carry each
worker's target and authoritative position; the HUD derives the working count and
remaining time from that crew. Completion releases every worker. Tests compare
solo and paired build times, check non-overlapping work positions, and cover
stopping/removing individual crew members without phantom progress.

An explicit player attack keeps priority until cancelled or the enemy is lost.
Idle weapons choose the closest live enemy in range by continuous world distance,
with stable IDs breaking ties. This replaces first-array-entry selection, which
favored early-created Cores. AI assault commands also choose the nearest reachable
enemy instead of always choosing a Core. Focused rules cover closer troops,
closer buildings, ties, explicit orders and the return to automatic targeting.

`cooperative-builders-headless.log` records eight native checks, including both
Builders running imported `Build` clips at separate work positions. The latest
cluster matrix checks the same two-worker crew in both clients' encrypted
snapshots during standalone and routed play. Rendered follow-up evidence lives
in `rendered-cooperative-construction.log` and `cooperative-builders.mp4` with
numbered frames; earlier single-worker captures remain as historical evidence.

## Larger maps, elevations, zoom and presentation (2026-12-27)

`maps.lua` is now the sixth shared module. Verdant Frontier contains 721 hexes,
Frostbound Heights 1,027, and Twin Shores 919. Each recipe has open spawn ground,
designated resources, reachable high ground, larger cliff edges, and deterministic
ramp approaches. Twin Shores has a channel with three crossings. Hosts select the
recipe in the lobby; room creation rejects unknown IDs, and clients rebuild the
terrain from the authoritative snapshot's map identity. Unique presentation
generations prevent deferred removal of one map from deleting the next map's actors.

`Hex.can_step` limits land movement to a one-level change (0.5 m). Pathfinding
routes around higher ledges, including downhill jumps. Actors carry continuous Y
alongside X/Z; both the simulation and rendered interpolation follow climbs.
Construction also needs an adjacent work position within that height limit.
Picking intersects the actual elevated tile surface rather than a global Y=0 plane.
Imported Blender tiles sit above separate cliff columns; snowy forests use their
own imported mesh. A continuous sea avoids an outer water-grid silhouette.

The shared engine addition is `Input.mouse_scroll()`: normalized SDL wheel/
trackpad deltas, including fractions, available through the Lua binding and stub.
Raw platform collection and input replay already preserved these deltas; the Lua
query was missing. The camera uses exponential wheel steps, smooth convergence,
and a zoom-dependent 48–88 degree pitch. Q/E remain available. Native scripting,
stub-contract, platform-input and input-replay tests pass in Linux Release.

Original SVG symbols now identify population, coins, help, exit, home, army,
cancel, stop, building and selected-object stats. Source SVGs and the CairoSVG
import script are checked in with the example. Model thumbnails are 384-pixel
Blender renders. Troops have rounded helmets, clothing, equipment and beveled
silhouettes; forests have varied layered canopies, and rocks use clustered crags.
Forest meshes are joined by material to avoid one submission per tree part.
Ambient/direct lighting and 2048-pixel shadows give the geometry more definition.
This improves the prototype; it is not a claim of reference-game art parity or a
completed authored-map balancing pass.

Current retained qualification below `~/.local/state/demi-engine/benchmarks/empires/`:

- `polish-headless.log`: nine native gameplay checks, including map replacement,
  raised-tile picking, overhead camera pose and a rendered uphill movement fixture.
- `rendered-polish-final.log`: nine visible Release/Vulkan checks, with screenshots
  `polished-builders.png`, `verdant-overhead.png`, `frostbound-overhead.png` and
  `twin-shores-overhead.png`. Those map screenshots precede the added native ramp
  fixture; the later headless run includes it. Test-only stages are marked on-screen.
- `wheel-tactical.png`, `wheel-intermediate.png`, `wheel-overhead.png`, and
  `wheel-close.png`: a normal, non-E2E client driven by actual X11 wheel events.
  XWayland pointer warping across the scaled display layout did not reliably click
  the lobby controls in this helper, so these captures remain on Verdant Frontier.
  Lobby selection itself is exercised through native `Test.touch` in the E2E suite.
- `cluster-20261227-185736/` and `polish-cluster-test.log`: standalone and seed/two-leaf
  TLS tests cover all three map identities, invalid-map rejection, cooperative work,
  ownership and failure cleanup. The native lobby run passes ten checks.

Both projects validate and the then-six shared sources match. The previously documented
unrelated terrain-cache renderer assertion remains outside this focused gate.

## Six players, authored coastlines and verified limits (2026-12-27 follow-up)

The earlier radial island recipes were replaced with explicit silhouettes and
crossings: an irregular continent, a snowy crescent with satellites, two elongated
shores, a six-island hub layout, and a desert bastion/delta. All have six distinct,
land-connected starting regions. Each map has ten black offshore oil markers at
least three hexes from land or bridges. Income structures have no count cap;
their designated resource sites are the constraint.

Bridges are imported Blender timber meshes on raised decks with gradual shore
approaches. Land units use the deck; boats use water height beneath it. Turns use
two half-spans per cell to avoid gaps at axial heading changes. Buildings cannot
occupy crossings. Actual close-up and overview captures verify the joined spans.

Rooms admit six humans and reject a seventh. Empty seats become AI on start;
solo play defaults to six and offers 2/4/6 seats. The HUD has six team colors and
slots. Directory summaries use player counts instead of member-name arrays to
keep the full seed/leaf listing bounded.

`snapshots.lua` is the seventh shared module. Large states use multiple encrypted
TLS messages, with 64 actors per page. The client handles duplicate/out-of-order
pages, rejects inconsistent/oversized envelopes and duplicate actor IDs, and
publishes a tick only once complete. Its conservative bound follows the largest
finite map (2,107 grid cells) plus 6×45 units: 2,377 actors in at most 38 pages.
This removes transport pressure as a reason to invent a gameplay building cap;
the old arbitrary 24-building ceiling was removed. It does not qualify aggregate
bandwidth or every room simultaneously running at the spatial ceiling.

The user's final population choice is 5 starting slots, +5 per completed House,
eight Houses and 45 maximum units. Eight is an explicit custom override of the
six Houses observed in the original. Construction blueprints reserve count-cap
slots; unfinished Houses provide no population. Queued recruits reserve population,
and selling/destroying a structure releases its building slot.

The user supplied the current original building caps after checking in-game.
The current roster enforces Houses 8 (custom), Hospitals 2, Training Camps 5,
Harbors 3, Vehicle Factories 4, Turrets 16 and Walls 100. Income buildings remain
site-limited. `Catalog.build_limits` also records Helipads 4, Anti-Tank Mines 10,
Naval Mines 10, Gates 10, Air Defense 6 and Missile Defense 5. Those six types are
outside the representative roster, so they have no misleading build buttons or
pretend mechanics. Their cap values are retained for actual future implementation.
The older [v0.6 notes](https://devforum.roblox.com/t/mini-empires-v060-changelog/3110422)
only establish a historical House-cap change; the user's checked list supersedes
that incomplete historical reference for this task.

## Beveled caps and stone foundations

The imported land models now have a manually modeled sloping bevel, narrow colored
cap and a separate 0.72 m stone body, with matching columns below raised ground.
Sand uses sandy faces and sandy columns instead of stone. The pointy-top footprint
is retained: the X extent is ±1.37265 m, with a 1.585 m circumradius. New geometry
does not rotate the grid back into the earlier triangular-gap failure.

Forests contain twelve smaller pines with varied heights and layered canopy
materials; snow forests use a separate blue-white material set. Gold deposits use
surface seams on rock instead of gold pyramids. Two transparent shallow-water bands
read around the coastline. All of these models were built/exported in Blender and
reimported through AssetImporter; source `.blend`/scripts remain outside generated
directories. The actual runtime, rather than only Blender thumbnails, was inspected.

Latest persistent evidence under the same Empires artifact directory:

- `building-caps-rules.log`: 29 pure rule checks, including every implemented cap,
  blueprint reservations, free slots after destruction, uncapped income buildings,
  the 5/+5/8/45 population rule and boats beneath bridges.
- `beveled-headless.log`: nine native checks; `rendered-beveled-final.log`: nine
  visible Release/Vulkan checks, including all five map replacements.
- `beveled-terrain-close.png`: the actual snow cap, exposed stone, forest and
  coastline at the oblique tactical angle. `six-player-builders.png` records the
  updated green terrain; `six-player-*.png` records the five silhouettes and the
  joined bridge close-up. Test-only scenes are labeled on-screen.
- `building-caps-cluster.log` and `cluster-20261227-224738/`: six real TLS clients,
  seventh-seat rejection, all five maps, native lobby input, authority checks,
  seed/two-leaf routing and failure cleanup. The native lobby run passes ten checks.

Both projects validate, all seven shared modules match, and `git diff --check`
passes. No full repository green gate or art parity with the original is claimed;
the unrelated terrain-cache renderer assertion recorded above remains unresolved.

## Flush profiles, bridge landings, larger maps and mouse drags

The colored cap no longer projects beyond the stone: both have a 1.585 m outer
radius. The top inset is now only 0.025 m and the colored band is 0.06 m deep.
Stone sides and extension columns have matching footprints and meet without an
overlapping shoulder. `flush-profile-check.txt` checks the exported primitive
accessor bounds for every stone-backed tile type and reports zero cap overhang.
Blender source and imported runtime meshes were both updated.

The first land tile at each bridge end is explicitly raised to deck height.
Approach ramps begin behind the landing. The former one-step-down landing was
traversable but looked detached; connectivity alone was an insufficient check.
Rules now test every incoming/outgoing end against its land elevation, and native
captures inspect both ends of the middle Twin Shores crossing at close zoom.

Authored map silhouettes, starts and crossings scale by 1.6 while tile, building
and unit sizes stay fixed. Actual land/bridge counts changed as follows:

| Map | Before | After |
| --- | ---: | ---: |
| Verdant Frontier | 894 | 2,277 |
| Frostbound Heights | 785 | 1,995 |
| Twin Shores | 797 | 2,003 |
| Crosswind Isles | 685 | 1,680 |
| Dune Bastion | 912 | 2,316 |

The two TSV size snapshots retain the measurements. Overview zoom now fits land
bounds rather than padding a full sea grid. Minimap terrain is baked from those
same authoritative Lua recipes through `tools/build_minimaps.py`, CairoSVG and
AssetImporter. One imported texture replaces thousands of live HUD nodes; six
live core markers remain separate. The largest finite grid now has 5,419 cells,
so the conservative snapshot envelope is 5,689 actors / 359 bounded pages including AI route spillover.

Left-button hold/drag displays a box and selects enclosed friendly mobile actors,
without issuing move/build/attack orders. Every selected member receives a yellow
ring. A short click retains selection/order behavior. Right press immediately
cancels selection/placement, and a held right drag pans in camera-scaled world
units. HUD-owned or cancelled left presses cannot become later world clicks.
`selection_drag.lua` owns click/drag classification; camera math remains in the
client-only camera module. Touch swipes exercise the same selector in native E2E.

Current retained qualification:

- `landings-rules.log`: 32 pure checks, including quantitative land growth, every
  flush bridge end, pointer cancellation/HUD ownership, and camera drag math.
- `landings-headless.log`: ten native checks. `rendered-landings-reviewed.log`:
  ten visible Release/Vulkan checks, including group material highlighting.
- `reviewed-landing-west.png`, `reviewed-landing-east.png`, `reviewed-builders.png`
  and `reviewed-terrain-close.png`: inspected in-game connection/profile close-ups.
  `reviewed-{verdant,frostbound,twin-shores,crosswind,dune}.png` records all five
  enlarged overviews. `reviewed-selection-box.png` and `reviewed-selected-group.png`
  record drag selection and group highlighting.
- `mouse-controls.replay.json`, `mouse-controls.mp4` and `replay-camera-{before,after}.png`:
  a non-E2E native client consumes raw mouse button/position frames through the
  engine's input-replay path. The recording visibly selects three normally produced
  Builders, clears selection on right press, and pans during the held right drag.
- `landings-cluster.log`, `cluster-20261227-232125/`: all five maps, six real TLS
  clients/seventh-seat rejection, native lobby, routed authority and node cleanup.
- `landings-release-frames.csv`: retained Release/Vulkan 2560×1440 per-frame trace
  from the first expanded-map E2E capture. It includes startup and deliberate map
  replacements, so it is diagnostic evidence rather than a steady-state benchmark.

Both projects validate and all seven authority modules match. These focused checks
do not resolve the older unrelated terrain-cache renderer assertion above.

## Movement feedback, rendering cost and startup (2026-12-29)

Accepted local troop move/attack commands show a blue ground spot at the picked
position for 1.1 seconds. Network commands show the spot when issued; server
validation still decides whether the command takes effect. AI-controlled mobile
actors expose their walking intentions as green ground ribbons, including in
network matches and after a disconnected seat becomes AI. Human orders are not
included in that route field. Completed/dead routes and map changes retire the
feedback objects. Ribbons reuse unchanged geometry and update at simulation
cadence, rather than creating an entity per segment or uploading every frame.

AI routes encode neighboring axial directions as digits 0–5, one byte per step.
Snapshot pages retain the 64-actor ceiling and allow at most 16,000 route bytes
per page. Long routes therefore spill into extra messages instead of exceeding
one TLS frame. The conservative page ceiling is now 359; the assembler separately
bounds total actors and route lengths and still publishes complete ticks only.
The native JSON test checks direct and routed messages below 60,000 bytes with
5,689 synthetic actors and 270 routes of 5,000 bytes each. This is a protocol
correctness envelope, not a sustained bandwidth qualification.

The dominant measured cost was repeated imported model/material preparation and
submission, rather than the frozen scene's Lua update. The renderer now groups
matching opaque imported sections across ordinary entities as well as explicitly
authored instances. Animation, transparency, custom shader programs, deformations
and fades retain their existing paths. A focused native regression verifies
matching sections, live tint separation, transparency and rejoining a group.

The example also places static terrain in spatial MeshInstances3D batches,
partitioned into 24-meter regions. Resource props remain individual so construction
can hide them. Imported Blender geometry, elevations, rotations and lighting are
preserved. Close and overview triangle counts remain exactly 81,204 and 370,012;
the reduction comes from shared preparation/submission.

Persistent source, CSV traces, logs, scripts and screenshots:

`~/.local/state/demi-engine/benchmarks/empires/performance-20261229-175733/`

Release/Vulkan, RTX 3070 Ti Laptop GPU, 2560×1440, seed 1001, six empires and 12
actors. The benchmark freezes simulation to isolate rendering, holds close and
overview poses for 240 frames each, then replays rapid wheel inputs. The first
30 frames of each held pose are excluded; all rapid-zoom frames are retained.
CPU frame work excludes the presentation interval. GPU timings are asynchronous
and must not be added to CPU scope durations.

| Metric | Baseline | Final | Final repeat |
| --- | ---: | ---: | ---: |
| Close CPU frame p95 / p99 | 14.11 / 14.70 ms | 4.93 / 5.29 ms | 4.60 / 5.04 ms |
| Overview CPU frame p95 / p99 | 61.24 / 63.70 ms | 14.55 / 29.52 ms | 10.51 / 10.84 ms |
| Overview CPU render preparation median | 56.94 ms | 9.35 ms | 8.43 ms |
| Overview GPU median | 15.26 ms | 4.46 ms | 4.52 ms |
| Overview batches | 11,788 | 653 | 653 |
| Rapid-zoom CPU frame p95 / p99 | 60.69 / 63.19 ms | 10.67 / 12.54 ms | 10.31 / 12.56 ms |

`comparison.json` and `summarize.py` retain the exact values, frame counts, maxima
and binary hash. The final run contains several roughly 30 ms CPU spikes in the
settled overview; they remain in the reported p99. They did not repeat in the
follow-up, whose main-thread scheduler samples are in `repeat-scheduling.json`.
Their cause is not established. This is not a worst-case 270-moving-unit,
sustained-power, cross-platform or reference-Roblox performance comparison.

The loading screen exposed serial preload publications: each project startup
asset was prepared and activated individually, rebuilding the renderer's resident
resource set repeatedly. `assets/startup.asset-group.json` now declares the same
roots in one startup request, using the existing asset-group workflow. The group
owns their lifetime. The `measure_startup.py` comparison uses the same binary and
private project, changing only individual versus grouped roots. Process launch to
first game frame was 43.27 seconds versus 1.96 seconds; from Vulkan initialization
to that frame it was about 40.95 versus 1.32 seconds. These are warm-cache samples,
not clean-driver cold-start guarantees. See `startup-comparison.json`.

The initial video caught one entirely black window frame during the first
close-to-overview transition, rather than independently reproducing a HUD-only
failure. The optimized rapid-zoom capture kept the opaque resource panel visible
in all 421 samples at 30 Hz (`terrain-batched-hud-hud-check.json`). No separate HUD
root cause or universal fix is claimed. `movement-feedback.png` was inspected to
verify the blue spot and green ribbon; `optimized-close.png` and
`optimized-overview.png` verify retained terrain and HUD presentation.

Qualification: 34 shared Lua rule checks, 11 visible desktop interaction checks,
11 headless checks including the route-heavy native JSON budget, both project
validators, the focused native batching regression, and the standalone/native
lobby/federation/node-failure TLS runner pass. The native TLS lobby variant runs
12 checks including its additional network interaction. Logs are retained at the Empires
benchmark root and `cluster-feedback-20261229/`. `git diff --check` passes. The
broader `demi-bgfx-renderer3d-tests` still fails its pre-existing terrain-cache
retired-height-texture assertion (currently line 3306); no full-suite green claim
is made and that unrelated cache behavior was not changed.
