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
  accumulate color in linear light. The longest grid axis has 32 cells; other
  axes retain cubic cell dimensions. Display colors quantize to five bits.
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
opacity-coverage, shading or temporal error bound. Transitions currently switch
representations without fades.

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

The default foliage residency admission budget is now 1,024 MiB. It allocates on
demand; it is not an eager 1 GiB allocation, a whole-process RAM limit, or the
device's total VRAM limit. Accounting includes tile payloads, ordered placement
snapshots and retained/uploaded brick bytes. Shared model/prototype assets,
textures, terrain, other engine allocations, driver overhead and transient
allocator working memory remain separate. Two preparation jobs can be pending;
each initially reserves an estimated 16 MiB. Ready payloads are checked against
the budget before adoption. GPU uploads advance over presentations with a
4 MiB admission target (an individual resource upload is indivisible).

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
- `Renderer3D.foliage.tile_budget_misses` — selections deferred by upload budget

`demi-foliage-voxel3d-tests` asserts all three tiers (far aggregate, selected
child aggregates, mid per-model VoxelTile, near source copies) and that a
32-tree far selection uploads only the root aggregate (one of seven hierarchy
tiles), rather than every level eagerly.

## Alpine runtime validation of tile residency

A 6,000-frame Linux Release run under Xvfb/Vulkan at 1280×720 (software
Vulkan) on `examples/terrain_3d` reached Alpine terrain and canopy publication.
The initial terrain cover alone took until about frame 2181 under this setup, so
shorter captures are not foliage evidence. The first foliage-ready frame was
2213 and the final frame reported:

| Metric | First ready (frame 2213) | Final (frame 5999) |
| --- | ---: | ---: |
| Ready foliage sources | 1 | 40 |
| Total hierarchy tiles | 1,505 | 53,234 |
| Uploaded GPU tiles | 39 | 3,922 |
| Mid-tier VoxelTiles selected | 705 | 1,730 |
| Far-tier AggregateTiles selected | 38 | 3,590 |
| Instances represented by tiles | 789 | 12,881 |
| GPU atlas bytes | 16 MiB | 128 MiB |
| Charged foliage resident bytes | 36.1 MiB | 1,015 MiB |
| Source/preparation budget misses | 0 | 1 |

Only 3,922 of 53,234 hierarchy tiles (7.4%) ever needed GPU residency for this
camera, and the 128 MiB atlas held them. The run produced 2.74 million triangles
per frame and averaged 25.1 ms per frame on software Vulkan; that is a
functional residency validation, not a GPU performance claim. Raw capture:
`/tmp/terrain3d-foliage-6000.csv` (temporary local evidence). The per-frame
scope `Renderer3D.foliage.prepare` stayed below 0.2 ms while 40 sources were
active.

Still required for the reference's overall system:

1. GPU cluster-level near geometry, culling/compaction and indirect submission;
   source model rendering here is not a Nanite-equivalent CLOD implementation.
2. Occlusion-driven page requests and independently resident hierarchy levels,
   compact/cooked volume caching, and much larger real authored populations.
3. Coverage/density-aware volume filtering, temporal transitions and wind.
4. Near screen-space indirect lighting, a lit world-space voxel clipmap and
   their visibility/energy integration. This path does not implement voxel GI.
5. Repeated same-hardware 1440p captures meeting 16.67 ms with controlled p95/p99,
   then separate 4K qualification. No ten-million-tree or universal 60 FPS claim.
