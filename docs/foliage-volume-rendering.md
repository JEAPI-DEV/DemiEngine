# Regional foliage volumes: first implementation

2026-12-23. Linux Vulkan; prototype/experimental 3D work, not a production-scale
forest qualification or completion of the near-geometry/GI roadmap.

## Reference and scope

The user's reference is [Chlorophyll's forest showcase](https://www.youtube.com/watch?v=VC_NUxbeA0E).
A local 640×360, 30 fps copy was inspected across its 438-second duration, including
the wooded valley at 200 seconds and distant canopy at 300 seconds. Its recording
format does not establish runtime performance. The developer's
[public FAQ, reproduced here](https://www.neogaf.com/threads/chlorophyll-engine-10m-trees-15km%C2%B2-test.1704147/),
describes GPU cluster traversal, per-model voxel representations, aggregate
forest proxies, and separate screen-space/voxel indirect lighting. This code
implements a first geometry → voxel → aggregate boundary, not those unpublished
engine internals or its reported population/resolution performance.

The previous synthetic population API, per-cell virtual-count override, colored
crossed-card proxy builder, and their CPU/GPU caches have been removed. The new
representations derive from real imported triangles and actual published
placements. There is no global ten-million-tree counter standing in for content.

## Ownership and behavior

- `FoliageVoxelVolume3D` handles CPU triangle sampling and volume aggregation.
  Static model asset preparation supplies bind-pose vertices, material sections,
  decoded albedo, base tint and alpha cutoff. Samples reject masked texels and
  accumulate color in linear light. A per-model prototype's longest grid axis
  has 32 cells (aggregate nodes use 16); other axes retain cubic cell
  dimensions. Display colors quantize to five bits.
- `FoliageTileHierarchy3D` partitions a batch's ordered source copies on workers.
  Internal nodes combine child volumes; leaves combine transformed prototype
  voxels. Bounds retain real positions, height, rotation, scale and mesh size.
  A selected ancestor owns its complete membership and stops descendant walks.
- `FoliageVolumeRenderer3D` owns asynchronous requests, main-thread publication,
  cache admission, GPU uploads, view selection and retirement. Stable batch IDs,
  world registry identity, instance content revision, prototype lifetime and
  mesh size invalidate reuse. Worker jobs own their inputs and cancellation;
  they do not borrow entities, call Lua, write profiler state, or submit GPU work.
- `FoliageVoxelBrick3D` uploads a volume as a nearest-sampled sRGB 2D slice atlas.
  `FoliageBrickBindings3D` adds grid/ray parameters to ordinary batched commands.
  A shared 12-triangle bounds mesh dispatches voxel-boundary traversal in the
  fragment shader. Empty cells discard; occupied cells write their hit-surface
  hardware depth, lighting, shadow depth and analytic optical depth.

Regional collision-free visual canopy batches use this path. Ground cover stays
on its ordinary instanced path. Animated, deformed, translucent, custom-material
and explicitly textured overrides retain source rendering. OpenGLES keeps source
rendering pending device qualification. There is no public JSON/Lua API change.

Selection uses the viewing camera's effective pixel height and projection, even
for shadow/optical passes. At close range the original detailed source geometry
remains. Mid range instances share one model brick. Far range accepts an
aggregate when its accumulated voxel footprint is small enough on screen; its
source transforms are not visited or submitted individually. Selection tests
actual transformed bounds and preserves authored cull distances. Source rendering
continues until every replacement resource for that source is ready, including
on edits, cancellations, admission failures and world replacement. The 1.5-pixel
selection threshold is a voxel-quantization policy, not a certified silhouette,
opacity-coverage, shading or temporal error bound. Transitions use an ordered
screen-space dither band (see LOD crossfades below).

The shared surface-lighting implementation shades hit positions rather than
box faces. Matrix bases are obtained by transforming basis vectors explicitly;
indexing a matrix as if GLSL/HLSL storage conventions were identical put the
first brick at the origin and broke depth. The actual Vulkan regression caught
this. Volume shading uses coarse normals and base color; fine normal/occlusion
maps, animated wind and thin-leaf transmission remain source-geometry features.

## Budget and measurement controls

The initial exposed-voxel-face implementation was rejected: the 1440p opening
capture rose to roughly 12 million triangles, used its initial 256 MiB budget
for only seven sources, and the GPU median rose above 23 ms. It is not retained
as an alternate renderer. Compact bricks replace that geometry with atlas data
and one shared bounds mesh.

The foliage residency admission budget defaults to the host's physical memory
minus a quarter of it (at least 1 GiB reserved for the OS and other programs).
On this 30.5 GiB host that is about 22.9 GiB. The cache allocates on demand, so
this is an admission cap, not an eager allocation, a whole-process RAM limit, or
the device's total VRAM limit. Accounting includes tile payloads, ordered
placement snapshots and retained/uploaded brick bytes. Shared model/prototype
assets, textures, terrain, other engine allocations, driver overhead and
transient allocator working memory remain separate. The number of pending
preparation jobs is `max(2, renderer worker count)`; each initially reserves an
estimated 16 MiB. Ready payloads are checked against the budget before
adoption. GPU uploads advance over presentations with a 4 MiB admission target
(an individual resource upload is indivisible). `DEMI_FOLIAGE_CACHE_MIB`
overrides the computed cap for controlled experiments.

Developer-only controls, read when the renderer is created:

```sh
DEMI_FOLIAGE_VOXELS=0 ./build/linux-release/demi run --project examples/terrain_3d
DEMI_FOLIAGE_CACHE_MIB=1024 ./build/linux-release/demi run --project examples/terrain_3d
python3 scripts/profile_foliage_flight.py --voxels off --output /tmp/foliage-before
python3 scripts/profile_foliage_flight.py --voxels on --cache-mib 1024 --output /tmp/foliage-after
```

The native probe uses a private project/XDG copy, a fixed 2560×1440 render view,
VSync and a requested 60 FPS cap. It follows the existing ground route, then
adds an elevated forest view. CSV/JSON distinguish frame interval, CPU frame
work, GPU time, p95/p99, hitches, triangles, cache activity, actual represented
instances and selected aggregate tiles. A recorded 1440p video or small GPU
median alone is not proof of locked 60 FPS. The actual physical refresh rate
and render dimensions are retained in the trace.

## Validation and remaining gates

CPU tests cover opacity, source color, invalid input/cancellation, hierarchy
membership, translated placements, near/far selection, source edits, teardown
and world replacement. Real Vulkan readback tests cover voxel color, empty cells,
ordinary/instanced paths, perspective/orthographic rays, an occluder behind the
empty bounds face but in front of the occupied voxel, and analytic MRT depth.
Shader variants compile for GLSL, GLES and SPIR-V; compilation is not Android
render qualification.

## Three tiers and on-demand tile residency

The current selection maps the reference's three tiers onto explicit owners:

- **Near — source instances**: when neither a prototype voxel nor an aggregate
  tile is fine enough, `FoliageVolumeRenderer3D::select` returns the source
  copies in `ordinaryCopies`; `SceneVisibility3D` draws them through the normal
  instanced source path.
- **Mid — VoxelTile**: one per model prototype
  (`FoliageVolumeRenderer3D::State::Prototype::gpu`). Instances of that model
  share one GPU brick; `FoliageVolumeDraw3D::aggregate` is false and
  `sourceInstances == 1`.
- **Far — AggregateTile**: a `FoliageTileHierarchy3D` ancestor combining its
  complete membership. `aggregate` is true and `sourceInstances` is the node's
  placement count. Selecting an ancestor stops the descendant walk.

Hierarchy tiles upload on demand instead of all uploading when a batch is
prepared. `beginPresentation` uploads only the shared model prototype;
`select` calls `State::uploadTile` for an aggregate node the first time it is
actually chosen. Uploads are bounded by `UploadBytesPerPresentation` (4 MiB) per
presentation. If a tile does not fit or fails to upload, selection falls
through to its children or to source instances for that frame, so no hole
appears while residency catches up. The renderer exposes this through
`FoliageVolumeStatistics3D` and the gauges:

- `Renderer3D.foliage.voxel_tiles` — selected mid-tier per-model voxel tiles
- `Renderer3D.foliage.aggregate_tiles` — selected far-tier aggregate tiles
- `Renderer3D.foliage.represented_instances` — placements represented by tiles
- `Renderer3D.foliage.total_tiles` — hierarchy tiles in ready sources
- `Renderer3D.foliage.uploaded_tiles` — tiles that currently own GPU bricks
- `Renderer3D.foliage.tile_uploads_this_presentation` — bricks uploaded this frame
- `Renderer3D.foliage.tile_evictions_this_presentation` — old bricks recycled this frame
- `Renderer3D.foliage.tile_budget_misses` — selections deferred by upload budget
- `Renderer3D.foliage.transition_tiles` — tiles currently dissolving in over finer geometry

Per-model prototype voxels use up to 32 cells on the longest axis. Aggregate
hierarchy nodes use 16 cells, reducing their payload to 16 KiB instead of
128 KiB; the 1.5-pixel projected-error test still decides when an aggregate is
acceptable. Hierarchy leaves cover up to 32 placements and a 96 m footprint;
larger patches split alternately along their longer placement axis, so far
aggregates replace genuine forest patches rather than 2–8 tree clumps.

GPU residency is reusable: `FoliageBrickAtlas3D` keeps per-page free
rectangles, and `FoliageVoxelBrick3D` returns its allocation on destruction. If
a selected aggregate cannot be uploaded because the atlas budget is full,
`FoliageVolumeRenderer3D` evicts the least-recently-used brick that was not
used in the current presentation, then retries; the node's CPU volume is
retained and re-uploads it if selected again. Whole entries still retire when
their vegetation cell leaves the world.

## LOD crossfades

Model LOD switches use a short dithered dissolve rather than a hard pop.
`ModelLodGeometrySelection3D` reports the outgoing model and a blend factor for
a 15% distance band after `medium_lod_distance` or `low_lod_distance` (clamped
so adjacent bands do not overlap). `PreparedMeshDraw3D` carries the coverage in
`u_alphaCutoff.yz`, and `demi_surface_lighting.sh` applies a 4×4 ordered
screen-space dither before depth/lighting: the outgoing model keeps the
complementary threshold set to the incoming model, so exactly one of the pair
writes each pixel. Both the main per-draw mesh path and the instanced opaque
plan (`OpaqueInstancePlan3D`) participate; animated LOD pairs retain the
discrete switch because they need two independent pose caches.

Foliage tiers use the same screen-space dither across a 1.5–2.25 pixel
projected-error band. While the error is in that band, the incoming aggregate
or voxel tile dissolves in (coverage quantized to sixteenths) over the still
visible finer geometry or source copies; at or below 1.5 pixels the tile is
opaque and the finer representation is dropped. Because the finer tier remains
present underneath the dither holes, no pixels are uncovered during the
transition. The `Renderer3D.foliage.transition_tiles` gauge counts tiles in
this band. Aggregate tiles are only eligible for nodes with at least 16 source
instances (`MinimumAggregateInstances`); smaller groups stay on the shared,
instanced per-model VoxelTile, avoiding thousands of unique small aggregate
draws and bricks.

Regional vegetation streaming also keeps already-prepared cells in a 1.5×
active-radius retention ring, biases demand by 35% of the active radius along
the camera forward direction, runs on the renderer's default worker count, and
admits up to the configured pending-job count per update. This reduces visible
cell addition/removal; disk/cooked tile paging and cross-model world tiles
remain future work.

`demi-foliage-voxel3d-tests` asserts all three tiers (far aggregate, selected
child aggregates, mid per-model VoxelTile, near source copies), the dither
overlap band, a moving/rotating camera sweep that accounts for every visible
placement, and that a 32-tree far selection uploads only the root aggregate
(one of seven hierarchy tiles), rather than every level eagerly.

## Moving-camera 2560×1440 capture

`scripts/profile_foliage_orbit.py` with `scripts/probes/terrain_orbit_flight.lua`
is the realistic moving check: the camera orbits a 400 m radius at 35 m above
raycast Alpine terrain while continuously rotating to look at the orbit center.
The render size is exactly 2560×1440 (verified by the `Renderer3D.viewport_*`
gauges). The stationary capture below is retained only as residency evidence.

```sh
# Real GPU (XWayland, RTX 3070 Ti Laptop, Vulkan)
DISPLAY=:0 VK_DRIVER_FILES=/usr/share/vulkan/icd.d/nvidia_icd.json \
  python3 scripts/profile_foliage_orbit.py --width 2560 --height 1440 \
  --seconds 30 --output /tmp/opencode/foliage-orbit-1440-nvidia2

# Software Vulkan control (Xvfb/llvmpipe)
xvfb-run -a -s '-screen 0 2560x1440x24' \
  python3 scripts/profile_foliage_orbit.py --width 2560 --height 1440 \
  --seconds 45 --output /tmp/opencode/foliage-orbit-1440
```

**Real GPU capture (RTX 3070 Ti Laptop, vendor/device 0x10de/0x24a0):**
Linux Release, XWayland/X11, Vulkan, 2560×1440, 30 s requested route, 839
frames total, 544 moving frames, 539 moving frames with foliage active (first
foliage-ready frame 300). Measurements are median / p95:

| Metric | Moving frames, final green/dense assets (RTX 3070 Ti) |
| --- | ---: |
| FPS (median / p5 / min with forest) | **19.11 / 15.82 / 4.49** |
| Frame interval | 52.34 / 63.19 ms |
| Frame total | 51.16 / 62.05 ms |
| Frame update | 7.30 ms |
| Render total | 43.50 ms |
| Render preparation CPU | 43.33 ms |
| Graphics GPU | 23.98 ms |
| GPU main view (`gpu_view.5.Main`) | 19.82 ms |
| GPU 4 shadow views (median sum) | 3.37 ms |
| `Renderer3D.extract_view` (5 views) | 17.88 ms |
| `Renderer3D.directional_shadow` | 19.00 ms |
| `Renderer3D.submit_meshes` | 12.59 ms |
| `Renderer3D.foliage.prepare` | 0.08 ms (p95 0.31 ms) |
| Scene triangles / shadow triangles | 4.89M / 6.45M median |
| Scene batches / shadow batches | 431 / 501 median |
| Mesh visible (median) | 422 |

Across matched final-asset RTX captures the moving median ranged from
**18.59 to 20.52 FPS** (frame interval 48.7–53.8 ms), with 55–110 ready
foliage sources and roughly 30–36k represented placements. The earlier
pre-density-increase run (20.8k represented placements) measured 24.67 FPS;
raising grove density and adding understory to match the lush reference scene
increased foliage work and lowered FPS accordingly. Per-5-second medians in the
final capture were 29.7, 22.2, 19.8, 19.2 and 20.3 FPS (the first bucket
includes startup/preparation).

**Software Vulkan control (Xvfb/llvmpipe):** the same 2560×1440 orbit measured
5.95 FPS median / 5.29 p5 (167.99 ms median frame interval, 190.11 ms p95),
with `Graphics.gpu` 48.66 ms and `Renderer3D.foliage.prepare` 0.058 ms. That
6 FPS result is the software rasterizer and must not be compared with a native
GPU capture.

**Foliage residency during the final RTX capture:** 109 ready sources, 23,075
total hierarchy tiles, 25,697 median / 29,169 maximum mid-tier VoxelTiles per
frame representing the same number of placements, 0 aggregate tiles in this
close orbit, 16 MiB GPU atlas, 105.8 MiB maximum charged resident bytes against
the 22.91 GiB admission budget, and 0 tile budget misses. Foliage preparation
is not the 19 FPS limit.

**Regional water/streams:** `RegionalTerrainSampler` now accepts graph `water`
nodes: it collects their `TerrainWaterAuthoring`, translates bodies into each
patch's local coordinates, carves patch heightfields through `carveTerrainWater`,
recomputes normals, and attaches `TerrainGraphArtifacts::waterResult`.
`RegionalTerrainSystem::preparePatch` publishes the resulting water meshes via
`buildTerrainWaterMeshes` as ordinary region-owned entities. The Alpine graph
contains a river node (`stream`) routed through the orbit valley and the
2560×1440 capture shows the watercourse in the scene. The
`regional_terrain_streaming_tests` target covers wet and dry patches, query
context construction, carving, and runtime publication of
`TerrainGeneratedWaterSurface`.

**Asset replacement for the reference look:** the Alpine showcase now uses the
official Poly Haven *Tree Small 02* green leaf diffuse + alpha maps
(https://polyhaven.com/a/tree_small_02, CC0, Rico Cilliers) in place of the
autumn leaf texture, and the distant-tree impostor atlas was re-baked from that
green source with the repository's `scripts/art/prepare_woodland_tree.py`.
The Alpine terrain graph was lowered to green rolling hills (FBM relief,
base heights 280–900 with 100–650 variation, snow/rock thresholds raised
above the new relief). The oak-grove palette uses `density` 0.012,
`candidate_spacing` 6, `spacing` 7 and cluster 150/0.88; meadow grass uses
density 0.28 at 1.85 spacing; wildflowers, shrubs and sorrel come from the
green `demi.environment.woodland` understory prefabs. A second voxelizable tree
species, Poly Haven *Island Tree 02* (`prefab://terrain/alpine_tree_island`),
was added from the local CC0 reference artifact with its leaf material converted
from BLEND to MASK so the alpha-tested voxelizer accepts it. All changes were
reimported through the normal asset pipeline and validate cleanly. Connected
regional water/streams remain unsupported by `RegionalTerrainSampler` and are
not yet replicated.

**Why the gap to the reference's 60 FPS video:** the remaining measured costs
on this machine are (1) 40.8 ms of CPU render preparation per frame: 5 full
`renderView` passes per camera (4 shadow cascades + main), per-view world
visibility extraction, ~25–30k foliage voxel instances processed on the CPU,
and ~420–640 batches; and (2) 21.7 ms GPU time, of which the main 2560×1440
pass is 18.6 ms with 3.75M scene triangles and 4.86M shadow triangles, 4× MSAA
and voxel fragment traversal. The reference engine's published description uses
GPU cluster traversal/indirect submission and whole-tile voxel proxies,
avoiding the per-tree CPU traversal and repeated view extraction that dominate
here. The video is 640×360 and does not by itself establish its hardware,
resolution or frame rate; our 2560×1440 hardware captures are 18.6–20.5 FPS
median.

## Alpine runtime validation of tile residency (stationary)

An earlier 6,000-frame Linux Release run under Xvfb/Vulkan at 1280×720 (software
Vulkan) on `examples/terrain_3d` reached Alpine terrain and canopy publication.
It is kept as a residency observation; the moving 1440p capture above is the
performance evidence.
The initial terrain cover alone took until about frame 2181 under this setup, so
shorter captures are not foliage evidence. The first foliage-ready frame was
2208 and the final frame reported:

| Metric | First ready (frame 2208) | Final (frame 5999) |
| --- | ---: | ---: |
| Ready foliage sources | 1 | 21 |
| Total hierarchy tiles | 1,505 | 14,315 |
| Uploaded GPU tiles | 0 | 4,338 |
| Mid-tier VoxelTiles selected | 789 | 1,605 |
| Far-tier AggregateTiles selected | 0 | 2,325 |
| Instances represented by tiles | 789 | 7,331 |
| GPU atlas bytes | 16 MiB | 112 MiB |
| Charged foliage resident bytes | 19.1 MiB | 45.6 MiB |
| Admission budget | 22.91 GiB | 22.91 GiB |
| Source/preparation budget misses | 0 | 0 |

During that run the ready source count reached 41, the hierarchy reached 54,603
tiles of which at most 10,728 were uploaded, and up to 15,842 placements were
represented by 4,888 mid VoxelTiles and 4,626 far AggregateTiles. The 22.91 GiB
system-aware admission budget never forced a miss or eviction in this capture.
The run produced up to 4.48 million triangles per frame and averaged 23.4 ms per
frame on software Vulkan; that is a functional residency validation, not a GPU
performance claim. Raw capture: `/tmp/alpine-final.csv` (temporary local
evidence). `Renderer3D.foliage.prepare` had a 0.048 ms median / 0.077 ms p95
while foliage was active. An earlier 6,000-frame run with 32³ aggregates and a
1 GiB cap reached 40 ready sources, 53,234 tiles with 3,922 uploaded, and 128
MiB atlas usage, confirming that demand upload keeps GPU residency far below
the full hierarchy.

Still required for the reference's overall system:

1. GPU cluster-level near geometry, culling/compaction and indirect submission;
   source model rendering here is not a Nanite-equivalent CLOD implementation.
2. GPU-side voxel hierarchy traversal; the shader still traces one CPU-selected
   voxel brick per draw.
3. Occlusion-driven page requests, independently resident hierarchy levels and
   cooked/disk volume caching for much larger real authored populations.
   Per-tile on-demand upload/recycling is implemented; the hierarchy is still
   prepared per scatter batch and built in memory. Animated model LOD pairs
   also retain a discrete switch.
4. Cross-model / world-space forest tiles that merge every vegetation type in
   one spatial tile instead of aggregating each scatter batch separately.
5. Per-view shadow extraction reuse across the four directional cascades.
6. Coverage/density-aware volume filtering and wind (foliage tiers now use a
   dithered crossfade; animated model LOD pairs still switch discretely).
7. Near screen-space indirect lighting, a lit world-space voxel clipmap and
   their visibility/energy integration. This path does not implement voxel GI.
8. Repeated same-hardware 1440p captures meeting 16.67 ms with controlled p95/p99,
   then separate 4K qualification. No ten-million-tree or universal 60 FPS claim.
