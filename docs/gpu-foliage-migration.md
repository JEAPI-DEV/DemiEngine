# GPU-driven foliage and GI migration plan

Status: in progress (migration document; keep this file current at every stage).
Baseline commit: `5935c181` — "Add regional water, green Poly Haven foliage,
and renderer optimizations".
Reference behaviour: Chlorophyll Engine forest showcase
(https://www.youtube.com/watch?v=VC_NUxbeA0E) and its public FAQ
(https://www.neogaf.com/threads/chlorophyll-engine-10m-trees-15km%C2%B2-test.1704147/).
Reference numbers are goals, not claims; every engine claim below is tied to
this repository's code or a recorded capture.

## 1. Objective

Move DemiEngine from a CPU-authored draw list to a GPU-driven, hierarchical,
streamable 3D renderer that can draw a large, dense, continuous forest at
2560×1440 and 60 FPS without visible LOD or chunk pops, while keeping the
existing deterministic gameplay world and authoring formats authoritative.

The intended reference mechanisms:

1. GPU coarse-to-fine culling of cells and tree/voxel hierarchies.
2. Per-tree voxel levels where the coarsest level can be checked on the GPU
   before descending.
3. Whole-patch forest voxel proxies whose tiles are streamed in and out of
   VRAM (and built/cached), so distant forest does not process every tree.
4. Screen-space near-field GI (SSILVB) plus a camera-centred world-space voxel
   clipmap for far-field light, without requiring hardware ray tracing.

## 2. Current architecture (as of commit 5935c181)

### 2.1 Runtime composition and data authority

- `src/demi/runtime/app/RuntimeApp.cpp` — standalone composition root and loops
  (headless, 2D, 3D). `stepSimulation` runs the fixed-step and variable-step
  systems, then the renderer.
- `src/demi/runtime/app/EmbeddedRuntimeSession.cpp` — editor Play loop (a
  second implementation of the same ordering).
- `src/demi/runtime/scene/model/World.h` — shared mutable world record:
  `EntityCollection` (EnTT pools), `UiDocument`, physics state, terrain owners,
  destruction world, debug state. The CPU world remains the authority for
  gameplay; render preparation reads it.
- `src/demi/runtime/terrain/RegionalTerrainSystem.cpp` — regional quadtree
  cover, patch preparation/publication, water publication, vegetation cells.
- `src/demi/runtime/scripting/LuaScriptHost.*` — gameplay VM and services.

### 2.2 Terrain and foliage data

- `src/demi/runtime/terrain/RegionalTerrainSampler.cpp`
  - Point sampling of the regional graph for `noise`, `constant`, `landform`,
    `elevation_mask`, `path_distance_mask`, `polygon_mask`, `height_blend`,
    `offset`, `output`, `biomes`, `scatter`, and now `water`.
  - `samplePatch` samples a `chunk_cells × chunk_cells` field (default 32×32),
    stitches edges, then carves graph water bodies into patch-local coordinates
    (`carveTerrainWater`) and attaches `TerrainGraphArtifacts` with
    `waterResult`.
  - `sampleTile` samples vegetation cells (canopy 512 lattice cells, ground
    cover 128) and now also carves water.
- `src/demi/runtime/terrain/RegionalTerrainSystem.cpp`
  - `preparePatch` builds terrain surfaces and now water surface entities via
    `buildTerrainWaterMeshes`, marks them `RegionSurface`, and publishes them
    through `publish()`.
  - `JobSystem jobs{max(2, defaultWorkerCount())}` (8 workers on this host).
- `src/demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.{h,cpp}`
  - CPU voxelization of real imported triangles with alpha-tested albedo and
    base tint. `FoliageVoxelVolume3D` stores `bounds`, `cellSize`,
    `geometricError`, `dimensions[3]`, and a dense `std::vector<uint32_t>`
    of packed display colors.
  - Per-model prototypes use up to 32 cells on the longest axis.
  - `aggregateFoliageVoxels3D` combines child volumes into an aggregate node
    and adds inherited geometric error.
- `src/demi/runtime/render/bgfx3d/FoliageTileHierarchy3D.{h,cpp}`
  - Builds a binary hierarchy over one scatter batch's ordered placements:
    nodes carry `bounds`, `geometricError`, `first`, `count`, `left`, `right`,
    `leaf`, and a shared `volume`.
  - Leaves cover up to 32 placements / 96 m footprint; aggregate volumes use
    16³ cells. Nodes with `count == 1` share the per-model prototype brick.
  - `bytes()` sums all dense node payloads.
- `src/demi/runtime/render/bgfx3d/FoliageVolumeRenderer3D.{h,cpp}`
  - `beginPresentation` scans `MeshInstancePreparation3D::EntitySource` entries
    that carry `TerrainScatterBatch.hierarchical`, starts async hierarchy jobs
    on the shared renderer `JobSystem`, and uploads the shared per-model
    prototype.
  - `select` walks the CPU hierarchy, applies a 1.5-pixel switch threshold with
    a 1.5–2.25 pixel dithered transition band, and returns either:
    - far aggregate tile (`aggregate = true`, `sourceInstances = node.count`),
    - mid per-model VoxelTile (`aggregate = false`, `sourceInstances = 1`), or
    - near source copy indices (`ordinaryCopies`).
  - On-demand tile upload is bounded by `UploadBytesPerPresentation = 4 MiB`;
    `State::uploadTile` uploads a selected node only when needed, and
    `State::evictOneTile` recycles the least-recently-used non-current brick when
    the atlas is full.
  - Admission budget defaults to physical RAM minus `max(1 GiB, 25%)`
    (`22.91 GiB` on this 30.5 GiB host), overridable with
    `DEMI_FOLIAGE_CACHE_MIB`.
- `src/demi/runtime/render/bgfx3d/FoliageBrickAtlas3D.{h,cpp}`
  - 1024×4096 RGBA8 sRGB nearest-sampled atlas pages with free rectangles.
    Pages are recycled while live; `residentBytes()` tracks GPU bytes.
- `src/demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.{h,cpp}`
  - A GPU brick record: atlas texture, bounds, grid dimensions, atlas
    coordinates, and the allocated atlas rectangle. Its destructor returns the
    rectangle to the page free list.
- `src/demi/runtime/render/bgfx3d/FoliageBrickBindings3D.{h,cpp}`
  - Adds `u_foliageGrid`, `u_foliageRay`, `u_foliageAtlas` to ordinary batched
    draw commands; `FoliageVolumeRenderer3D::submit` submits a 12-triangle
    bounds cube per brick through `MeshInstanceBatch3D`.
- Shaders:
  - `src/demi/runtime/render/bgfx3d/shaders/foliage_vertex.sh` — transforms the
    bounds cube and derives brick basis/root.
  - `src/demi/runtime/render/bgfx3d/shaders/demi_foliage_volume.sh` — exact
    voxel-boundary DDA in the fragment shader; at most 192 iterations; samples
    the atlas; writes hit surface world position, normal and device depth;
    `discard` when no occupied cell is hit.
  - `src/demi/runtime/render/bgfx3d/shaders/vs_demi_foliage*.sc`,
    `fs_demi_foliage.sc` — built-in programs `FoliageVoxel3D` and
    `FoliageVoxel3DInstanced`, plus depth variants.

### 2.3 Render data path and backend

- `src/demi/runtime/render/bgfx3d/SceneVisibility3D.{h,cpp}`
  - `extractVisibleMeshes3D(world, frame, jobs, terrainSelection, lodCamera,
    terrainResidency, terrainDemand, terrainPatches, materials, modelBounds,
    instancePreparation, preparedInstances, modelSections, compiledInstances,
    foliageCandidates)`.
  - Builds `ViewFrustum`/`SceneFrustum3D`; culls `MeshInstancePreparation3D`
    sources; expands visible instance copies; invokes `foliageCandidates`
    (`FoliageVolumeRenderer3D::select`) per source.
  - `PreparedInstanceView3D` caches per-view source visibility for the main
    view; keyed by world/camera pose/projection/viewport/shadow hull/pass.
- `src/demi/runtime/render/BgfxRenderer3D.cpp`
  - `renderFrame`:
    1. `collectSceneLighting3D`, `configureTerrainPresentation`.
    2. `foliageVolumes_.beginPresentation`.
    3. `shadows_.prepare`, then one `renderView(..., shadowPass=true)` per
       directional cascade (4 by default). Each shadow `renderView` repeats
       terrain patch extraction, `extractVisibleMeshes3D`, foliage selection,
       model/animated preparation and `submitVisibleMeshes`.
    4. Optional water capture (`prepareWaterCapture`); when a water surface is
       visible it selects the MRT analytic-depth path
       (`mainFrame.outputAnalyticDepth = true`).
    5. Main `renderView` (terrain patches, visibility extraction, terrain/
       animated preparation, surface ordering, sky/lights, terrain flush,
       `submitVisibleMeshes`, water/transparent, debris, particles, debug,
       overlay HUD/UI, post-process).
- `src/demi/runtime/render/BgfxRenderer3DMeshes.cpp`
  - `submitVisibleMeshes` resolves surface material, constructs
    `PreparedMeshDraw3D`, runs `FoliageVolumeRenderer3D::submit`, compiles
    `OpaqueInstancePlan3D` for instanced static sources, and submits through
    `MeshInstanceBatch3D`.
- `src/demi/runtime/render/BgfxRenderer3DOpaqueInstances.cpp`
  - Builds per-view `OpaqueInstancePlan3D` groups from visible copies; groups
    include dither coverage for LOD crossfades.
- `src/demi/runtime/render/bgfx3d/MeshInstanceBatch3D.{h,cpp}`
  - Groups draws by `Key` (mesh, texture, 10 uniform words including tint,
    metal/rough and LOD dither, unlit, material, source overrides, index
    range) and appends per-instance 4×4 matrices. `flush` issues one
    `GpuMesh3D::draw` or `drawInstanced` per group.
- Backend interface:
  - `src/demi/runtime/render/backend/RenderCommands.{h,cpp}` — abstract draw
    list API: `configureView2D/3D`, `submit(TransientDraw/BufferedDraw/
    InstancedBufferedDraw)`, `submitInstanceBatches`, `copyTexture`. No compute
    dispatch, no GPU buffers, no indirect draw.
  - `src/demi/runtime/render/backend/BgfxRenderCommands.cpp` — bgfx
    implementation. `InstancedBufferedDraw` is uploaded through
    `BgfxInstanceBufferPool` and issued with `bgfx::setInstanceDataBuffer` +
    `bgfx::submit`.
  - `src/demi/runtime/render/backend/GpuResources.h` /
    `BgfxGpuResources.cpp` — textures, buffers, shaders, uniforms, samplers,
    frame buffers.
  - `src/demi/runtime/render/backend/GraphicsDevice.h` /
    `BgfxGraphicsDevice.cpp` — bgfx init/frame advance/timing.
  - `src/demi/runtime/render/bgfx3d/GpuMesh3D.{h,cpp}` — vertex/index buffers and
    `draw`/`drawInstanced`; instance records are matrices only (64 bytes).
  - `src/demi/runtime/render/bgfx3d/ModelLodSampling3D.h` — CPU model LOD
    selection; now returns an outgoing `blendModel` and `blend` factor.
    Animated LOD pairs are explicitly kept discrete.
  - `src/demi/runtime/render/bgfx3d/PreparedMeshDraw3D.{h,cpp}` — carries dither
    in `u_alphaCutoff.yz`; `demi_surface_lighting.sh` applies ordered Bayer
    dithering.

### 2.4 Lighting

- `src/demi/runtime/render/bgfx3d/SceneLighting3D.cpp` — collects directional,
  point and spot lights and environment settings.
- `src/demi/runtime/render/bgfx3d/SceneLightBuffer3D.*` — additional light
  records.
- `src/demi/runtime/render/bgfx3d/DirectionalShadow3D.*` — 4-cascade shadow
  atlas and frames.
- `src/demi/runtime/render/bgfx3d/shaders/demi_surface_lighting.sh` — direct
  lighting, shadows, fog, alpha cutoff, dither and analytic depth. There is no
  GI pass and no voxel clipmap.
- `src/demi/runtime/render/bgfx3d/WaterSurfaceRenderer3D.*` and
  `src/demi/runtime/render/BgfxRenderer3DWater.cpp` — water/transparent pass
  and opaque scene capture for optical depth.

### 2.5 Current measured baseline

Measured on this host:
- GPU: NVIDIA RTX 3070 Ti Laptop (`0x10de/0x24a0`) with
  `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/nvidia_icd.json` and `DISPLAY=:0`.
- CPU: 16 logical cores, 30.5 GiB RAM.
- Standalone Release, 2560×1440 moving/rotating orbit
  (`scripts/profile_foliage_orbit.py` + `scripts/probes/terrain_orbit_flight.lua`),
  final green/dense Poly Haven scene:
  - 19.11 FPS median, p5 15.82, forest min 4.49;
  - 52.34 ms median frame interval, 63.19 ms p95;
  - `Frame.update` 7.30 ms;
  - `Render.total` 43.50 ms;
  - `Render.prepare_cpu` 43.33 ms;
  - `Graphics.gpu` 23.98 ms (main view 19.82 ms);
  - `Renderer3D.extract_view` (5 views) 17.88 ms;
  - `Renderer3D.directional_shadow` 19.00 ms;
  - `Renderer3D.submit_meshes` 12.59 ms;
  - `Renderer3D.foliage.prepare` 0.08 ms;
  - 4.89M scene triangles / 6.45M shadow triangles;
  - 431 scene batches / 501 shadow batches;
  - 109 ready foliage sources, 29,169 represented placements, 16 MiB atlas,
    105.8 MiB max charged residency, 22.91 GiB budget, 0 tile misses.
- Software-Vulkan control (Xvfb/llvmpipe), same resolution:
  5.95 FPS median, 167.99 ms median frame interval.
- Regional water enabled capture (`foliage-orbit-water`): 19.82 FPS median,
  50.45 ms frame interval; this capture was functional water validation only —
  the foliage fast path reported 0 selected voxel tiles while water capture was
  active and needs investigation (Stage 1.5 below).
- Status of tests at commit: 25 affected CTest targets pass; 4 smoke/headless
  targets pass; `demi validate examples/terrain_3d` checks 212 files with no
  diagnostics; `git diff --check` clean.

## 3. Missing architecture and dependency map

```
                 [Stage 1] shadow extraction reuse
                         |
                         v
 [Stage 2] GPU buffer/compute capability in RenderCommands/GpuResources
      /          |             \\                   \\
     v           v              v                    v
[Stage 3]     [Stage 4]      [Stage 5]           [Stage 6]
GPU instance    GPU voxel      world-space         animated LOD
compaction/      hierarchy      forest tiles +      crossfade +
culling           traversal      cooked proxy paging wind/coverage
     \\               |              |                    /
      \\              v              v                   /
       v        [Stage 7] voxel GI / SSILVB            /
        \\              |                               /
         v             v                              v
      [Stage 8] final qualification: 1440p / 4K moving routes,
                software fallback, regression suite, docs/map
```

Hard dependencies:
- Stage 3 (GPU instance path) and Stage 4 (GPU voxel hierarchy traversal)
  both depend on Stage 2 (GPU buffer/compute capability and a way to bind
  compute-written data to draws).
- Stage 6 (animated LOD crossfade) is independent of Stage 2/3/4 and can be
  implemented in parallel.
- Stage 5 (world-space tiles + cooked proxy paging) depends on a stable
  serialized voxel volume format; it does not require Stage 2/3/4 to build and
  test CPU-side, but final streaming benefit requires the GPU path.
- Stage 7 (GI) depends on the opaque scene capture/analytic depth already
  present and on a voxel descriptor policy; it is independent of Stage 3/4
  shader internals but shares render-pass ordering and uniform binding.
- Stage 1.5 (water+foliage fast-path investigation) is required before any
  final water qualification.

## 4. Stage plan

Each stage must leave the tree compiling and the affected test set passing.
Stages use capability fallbacks where a backend lacks support (Noop/OpenGLES),
but the Vulkan/desktop target must run the new path by default.

### Stage 0 — Baseline and instrumentation (DONE)

Files:
- `scripts/probes/terrain_orbit_flight.lua`
- `scripts/profile_foliage_orbit.py`
- `docs/foliage-volume-rendering.md`
- `scripts/generate_subsystem_map.py` → `docs/subsystem-map.html`

Acceptance:
- Reproducible 2560×1440 moving/rotating RTX capture and software control.
  Done; captures referenced above.

### Stage 1 — Shadow-pass extraction reuse (IMPLEMENTED)

Current problem:
- `BgfxRenderer3D::renderFrame` calls `renderView` once per shadow cascade.
  Each shadow `renderView` repeats `terrainPatches_.prepareExtraction`,
  `extractVisibleMeshes3D`, model/animated preparation and
  `submitVisibleMeshes`. `Renderer3D.directional_shadow` is 19.0 ms and
  `extract_view` is 17.9 ms in the final RTX capture.

Target design:
- Extract shadow-caster candidates once per presentation (source entities,
  instanced copies, terrain patches, foliage prototypes/aggregates) and cull
  them per cascade against each cascade's `ViewFrustum`/`ShadowCasterHull3D`.
- Keep exact caster coverage (including off-screen casters), model LOD
  selection with `shadowDistanceFloor`, `castsShadows`, `cullDistance`,
  animated/deformed sources, and foliage tiers.
- Reuse existing `SceneVisibility3D`, `PreparedInstanceView3D` and
  `BgfxRenderer3D` ownership; no parallel shadow renderer.

Acceptance tests:
- `demi-bgfx-renderer3d-tests`
- `demi-scene-visibility3d-tests`
- `demi-foliage-voxel3d-tests`
- `demi-foliage-voxel-gpu3d-tests`
- `demi-opaque-instance-plan-tests`
- Shadow draw/triangle counts identical to the baseline for covered regression
  scenes; 1440p RTX capture with lower `directional_shadow` / `extract_view`.

Implementation:
- `SceneVisibility3D.{h,cpp}`: new `ShadowCasterCache3D`,
  `prepareShadowCasters3D`, `prepareSourceGeometry`; cached source indices and
  prepared instance pointers; new `scannedSources`/`shadowCandidateSources`
  statistics and `Renderer3D.view.N.sources_scanned` /
  `shadow_candidates_reused` gauges.
- `FoliageVolumeRenderer3D.{h,cpp}`: per-presentation selection cache keyed by
  camera/LOD projection and cull distance (`selectionPreparationsThisPresentation`
  statistic), plus reusable `SceneFrustum3D`.
- `BgfxRenderer3D.{h,cpp}`, `BgfxRenderer3DModelLod.cpp`,
  `BgfxRenderer3DTerrain.cpp`: shared `ShadowCasterCache3D` prepared once per
  `renderFrame`; only shadow views receive it.
- Tests: `tests/scene_visibility3d_tests.cpp` (cascade cache parity, castsShadows,
  cull distance, off-frustum/far casters, receiver hull, per-cascade LOD floors,
  render-mask fallback), `tests/foliage_voxel3d_tests.cpp` (one selection prep
  across four shadow frames, cached/reference parity),
  `tests/bgfx_renderer3d_tests.cpp` (four shadow views reuse prepared
  candidates).

Verification:
- All 30 affected CTest targets plus the 4 smoke/headless targets passed.
- Offscreen Noop four-cascade benchmark (3,000 non-casting fillers, 300 casters,
  50 instanced batches × 300 copies, median of five): `directional_shadow`
  1.002 → 0.840 ms (−16.2%), `extract_view` 1.056 → 0.890 ms (−15.7%), total
  render 1.718 → 1.575 ms (−8.3%), shadow triangles unchanged at 31,464; new
  `Renderer3D.prepare_shadow_casters` ≈ 0.022 ms/frame.
- Direct extraction benchmark (4,300 entities, 20,000 copies): 10.144 ms/frame
  cached vs 11.406 ms/frame uncached, identical checksum.
- RTX 3070 Ti 2560×1440 moving capture with regional water active: 20.96 FPS
  median, 39.83 ms render preparation, 15.21 ms extract_view, 16.92 ms
  directional_shadow. Caveat: the water capture path left the foliage
  VoxelTile opaque-plan fast path inactive (`voxel_tiles=0`, `opaque_plan_copies=0`),
  so this capture is not a clean no-water Stage-1 A/B against the 19.11 FPS
  baseline; Stage 1.5 remains open.
- `git diff --check` clean.

### Stage 1.5 — Water capture and foliage fast-path investigation (RESOLVED)

The apparent fallback was a pass-selection/profiler bug. The real opaque MRT
pass selected and submitted its foliage and compiled instance plan. Then
`renderWaterAndTransparent` called `submitVisibleMeshes` with its default
both-pass selection on a transparent-only list. The empty opaque pass called
foliage submission and rewrote `foliage.voxel_tiles`, `opaque_plan_copies` and
other opaque gauges to zero. This also obscured the new GPU-instance counters.

The continuation now explicitly selects surface pass 1 (transparent). It keeps
the existing water/transparent draw order and does not rerun or reset opaque
submission. A real Vulkan renderer regression with water and two opaque copies
fails on the original call (`opaque_plan_copies == 0`) and passes on the fixed
call (`opaque_plan_copies == 2`, water capture active). The earlier water capture
numbers remain historical measurements, but their zero gauges are not evidence
that the foliage or opaque-plan rendering was disabled.

### Stage 2 — GPU buffer and compute capability in the render backend (IMPLEMENTED)

Files to extend:
- `src/demi/runtime/render/backend/GpuResources.h`,
  `GpuResources.cpp`, `BgfxGpuResources.cpp`
- `src/demi/runtime/render/backend/RenderCommands.h`,
  `RenderCommands.cpp`, `BgfxRenderCommands.cpp`
- Shader build in `cmake/DemiRendering.cmake` (compute shader variant)
- New tests in `tests/bgfx_gpu_resources_tests.cpp` /
  `tests/bgfx_render_commands_tests.cpp` (or new focused target).

New contracts:
- GPU storage buffers with read/write/compute flags
  (`GpuBufferHandle`, `createGpuBuffer`, `updateGpuBuffer`, `destroyGpuBuffer`)
  with byte-size accounting and Vulkan/Noop coverage.
- Compute program creation (`createComputeProgram` from a `.sc` compute shader)
  and `RenderCommands::dispatch(viewId, program, groupCountX, Y, Z, uniforms,
  buffers)`.
- A draw path that consumes a GPU-resident instance buffer rather than a CPU
  vector (either via a backend extension or fixed-size indirect substitute
  until a native indirect-draw path exists; if bgfx's public API cannot express
  draw-indirect, document the exact limitation and propose a backend patch).

Acceptance:
- Compute shader writes to a storage buffer, read back in a Vulkan test and
  verified; Noop fallback remains valid.
- No existing draw/list tests regress.

Implementation:
- `GpuResources.h` / `BgfxGpuResources.cpp`: `GpuBufferHandle`,
  `GpuBufferUsage` (`vertex`, `index32`, `indirect`, `computeRead`,
  `computeWrite`, `cpuUpdate`), `GpuBufferCreateInfo`, `BuiltinComputeProgram`
  (`InstanceClear`, `InstanceCull`, `InstanceIndirect`),
  `ComputeProgramCreateInfo`, GPU-buffer and compute-program methods with
  byte accounting, and `RenderDeviceLimits` compute/indirect capability fields.
  Compute-write buffers reject CPU initialization and updates. Noop reports
  compute/indirect limits as unavailable while still constructing embedded
  programs with dummy `CSH` binaries.
- `RenderCommands.h` / `BgfxRenderCommands.cpp`: `ComputeAccess`,
  `ComputeBufferBinding`, `ComputeDispatch`, 32-byte
  `DrawIndexedIndirectCommand3D`, `GpuInstanceView`, `IndirectDrawView`,
  `GpuInstancedDraw`, `dispatch` validation/native binding/dispatch, and
  GPU-instanced submission with ordinary, indirect and indirect-count paths.
  Decorators (`SceneLightBuffer3D`, `DirectionalShadow3D`,
  `MeshPbrBindings3D`, `FoliageBrickBindings3D`) forward both operations.
- `GpuMesh3D::drawGpuInstanced` submits `GpuInstancedDraw` with
  `GpuInstanceView`/`IndirectDrawView`.
- Compute shaders `cs_demi_instance_clear.sc`, `cs_demi_instance_cull.sc` and
  `cs_demi_instance_indirect.sc` compile to GLSL 430, ESSL 310 and SPIR-V via
  `cmake/DemiRendering.cmake`. Binding contract: clear counter WO stage 0;
  parallel cull source RO 0, visible WO 2, counter RW 3; finalize count
  RO 0, indirect WO 1. Clear, cull and finalization are separate ordered dispatches. Source records are 80 bytes (mat4 + bounds xyz/radius);
  visible records are 64 bytes (mat4); negative bounds radius skips plane tests.
- `tests/gpu_compute_gpu3d_tests.cpp` (Vulkan offscreen 64x64) dispatches the
  clear/cull/indirect compute programs, draws the compute-written instance
  buffer through `GpuMesh3D::drawGpuInstanced` and `FoliageBrickBindings3D`
  with real texture readback, covers plane culling and indirect/count
  submission, and rejects invalid compute buffers/access combinations.

Verification:
- `cmake --build --preset linux-release --target demi
  demi-bgfx-gpu-resources-tests demi-render-commands-tests
  demi-gpu-compute-gpu3d-tests demi-bgfx-renderer3d-tests
  demi-foliage-voxel3d-tests demi-foliage-voxel-gpu3d-tests`
- `ctest --test-dir build/linux-release -R
  "demi-(bgfx-gpu-resources|render-commands|gpu-compute-gpu3d|bgfx-renderer3d|foliage-voxel3d|foliage-voxel-gpu3d)-tests$"
  --output-on-failure` — 6/6 passed.

### Stage 3 — GPU-driven instance culling and compaction (PARTIALLY IMPLEMENTED)

Files/owners:
- `src/demi/runtime/render/bgfx3d/MeshInstanceBatch3D.*` (persistent group
  storage)
- `src/demi/runtime/render/bgfx3d/OpaqueInstancePlan3D.h`
- `src/demi/runtime/render/bgfx3d/SceneVisibility3D.*`
- `src/demi/runtime/render/BgfxRenderer3D.cpp`,
  `BgfxRenderer3DOpaqueInstances.cpp`, `BgfxRenderer3DMeshes.cpp`
- New compute shader(s) under
  `src/demi/runtime/render/bgfx3d/shaders/`.

Design:
- Maintain persistent per-source instance transform buffers keyed by source
  revision, world registry identity, and transform revisions.
- Compute pass performs frustum (and later occlusion/hi-Z) culling for
  ordinary instanced/static sources and writes compacted instance records
  (or zero-scale records if indirect draw is unavailable).
- CPU issues one batch per (mesh, texture, material, dither) group with GPU
  data; CPU no longer composes per-copy matrices each frame.
- For foliage prototype instances (VoxelTiles), reuse the same compacted
  instance mechanism; the CPU selects only tiles, not each tree.

Acceptance:
- Ground-truth cull equivalence tests (GPU cull vs current CPU cull) across
  random cameras and the moving probe.
- `Renderer3D.extract_instance_copies` / `opaque_plan_compile` / `lod_low`
  CPU scopes drop substantially; RTX 1440p moving capture improves vs 19.11 FPS.

Implemented first subset:
- `GpuInstanceCompaction3D` owns the bounded source/output streams and the
  clear → parallel compact → indirect-finalize sequence. Each 64-thread
  workgroup processes its own records, compacts locally and reserves one
  global output range. It never loops over the entire population.
- `GpuFarInstanceSources3D` keeps one immutable 80-byte source record and one
  64-byte output-capacity record per placement, plus 48 bytes of counters/
  commands per source. Stable IDs, registry/content revision, owner transform,
  mesh size, bounds and wind invalidate reuse. Preparation uses worker-owned
  COW snapshots; edits/pending data/unsupported sources keep CPU rendering.
  The current instance-buffer admission budget is 512 MiB, distinct from
  foliage volume residency. Upload failure retains source rendering.
- `BgfxRenderer3DGpuInstances.cpp` prepares eligible static opaque sources and
  submits their single-surface low model through the established material,
  PBR, wind and analytic-depth bindings. The initial policy admits batches
  with at least 256 copies and an authored low model.
- `SceneVisibility3D` keeps near, medium and transition-band copies on the CPU,
  rejects wholly far BVH nodes from CPU copy expansion, and hands the fully
  distant cohort to GPU distance/frustum compaction. The split begins after
  the existing 15% low-LOD transition band, preserving its dither behavior.
  Canopy hierarchy ownership, multi-surface low models, animation/deformation
  and custom/transparent materials retain their established paths. The Dec-24
  continuation below adds the eligible shadow low-model cohort, respecting each
  cascade's receiver hull and sampling floor. Noop and missing compute/indirect support fall back.
- `DEMI_GPU_INSTANCE_CULL=0` disables this optimization for matched controls;
  capable backends enable the scoped path by default.
- GPU visibility is not synchronously read back. `gpu_far.candidate_instances`
  and `source_records` are capacities, not visible populations. When
  `gpu_far.triangle_count_gpu_owned` is 1, the existing CPU triangle/visible-copy
  counters omit this GPU-owned cohort; do not compare them as total geometry.

Validation:
- Real Vulkan readback compares all output pixels with CPU-frustum/distance
  reference rendering across 4,093 source records, twelve fixed-seed camera
  variations, perspective/orthographic projection, translated scenes, an
  independent LOD origin, an empty result and a 129-record partial-workgroup
  tail. Source edit/reuse/eviction and the water counter regression also pass.
- The kernel benchmark compiles the historical `4fd44ac4` shader into a
  temporary binary and compares it with the three-pass replacement. On the
  RTX 3070 Ti Laptop, 1,048,576 all-visible records take 19.0908 ms median /
  19.2144 ms p95 on the historical kernel versus 0.5286 / 0.5376 ms on the new
  path. Half-visible: 17.5764 versus 0.3317 ms median. These are isolated GPU
  timestamps, not whole-scene FPS.
- Early same-binary 30-second 2560×1440 orbit control: CPU path 21.35 FPS
  median / 46.84 ms interval / 57.87 ms p95, scoped GPU path 24.99 FPS /
  40.01 ms / 51.65 ms p95. Extraction 14.93 → 11.43 ms, mesh submission
  12.05 → 9.36 ms; GPU time 23.17 → 24.92 ms. This is a CPU/GPU tradeoff,
  not a locked-60 result. Final post-counter-fix captures are recorded below.

Still required for full Stage 3: GPU LOD/crossfade classification and shared
multi-surface command ranges; broader shadow-source migration; integration with
GPU-owned voxel-tree decisions. The scoped improvement does not complete
Stages 3/4 or the reference renderer.

### Stage 4 — GPU-side voxel hierarchy traversal (IN PROGRESS)

The first canopy increment adds persistent voxel-instance records and GPU
per-view culling/compaction. CPU tier partitioning now runs once per presentation;
GPU hierarchy traversal and GPU tier choice below are still pending. See the
2026-12-24 canopy continuation for its ownership and qualification boundary.

Files/owners:
- `src/demi/runtime/render/bgfx3d/FoliageTileHierarchy3D.*`
- `src/demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.*`
- `src/demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.*`,
  `FoliageBrickAtlas3D.*`, `FoliageBrickBindings3D.*`
- `src/demi/runtime/render/bgfx3d/FoliageVolumeRenderer3D.*`
- Shaders: `foliage_vertex.sh`, `demi_foliage_volume.sh`,
  `vs_demi_foliage*.sc`, `fs_demi_foliage.sc`.

Design:
- Add a flat GPU hierarchy descriptor per source: node bounds, geometric error,
  child indices, placement range, and atlas/brick mapping. Upload once with
  the hierarchy.
- Replace the dense per-node CPU volume list with a page/atlas table; the
  shader starts at the root brick/descriptor and descends while projected
  error exceeds the pixel threshold, stopping at the coarsest acceptable level
  (the reference FAQ's "check coarsest level as soon as tree is tested"
  shortcut).
- Encode per-voxel opacity/coverage in addition to color where needed for
  filtering; keep the 1.5–2.25 px transition band and dithered crossfade.
- All traversal and LOD choice on the GPU; CPU only supplies source root and
  residency budget.

Acceptance:
- GPU readback tests for hierarchy level selection, depth, color, holes,
  opaque/instanced paths, dither, and moving camera equivalence.
- CPU `FoliageVolumeRenderer3D::select` per-copy loops removed from the frame
  path; `Renderer3D.extract_view` / `directional_shadow` drop accordingly.

### Stage 5 — World-space forest tiles and cooked proxy paging (IN PROGRESS)

Stage 5A implemented (codec foundation):
- `src/demi/assets/FoliageTileAsset.h/.cpp` defines the versioned, checksummed
  tile payload (`DMFGTIL1` magic, 96-byte explicit little-endian header,
  model/instance/order/node/cell sections, FNV-1a 64 trailer) with complete
  structural validation before publication.
- `tests/foliage_tile_asset_tests.cpp` and the `demi-foliage-tile-asset-tests`
  target verify round-trip, deterministic encoding, invalid layouts, corruption
  rejection, output untouched on failure, and atomic file write/read.
- Still to build for Stage 5: `FoliageWorldTile3D` cross-model aggregation into
  stable spatial keys, multi-model `buildFoliageTiles3D` overload, renderer
  paging integration, and cook/cache output wiring.

Files/owners:
- New `src/demi/runtime/render/bgfx3d/FoliageWorldTile3D.{h,cpp}` (tile identity,
  cross-model aggregation, serialization).
- `src/demi/assets/FoliageTileAsset.cpp` (or existing terrain payload codec)
  for cooked proxy format + checksum.
- `src/demi/assets/AssetCooker.cpp` / `TerrainAssetCook.cpp` for cook step.
- `src/demi/runtime/assets/RuntimeAssetService.cpp` /
  `TerrainVegetationWorld.*` for streaming ownership.
- `src/demi/runtime/render/bgfx3d/FoliageVolumeRenderer3D.*` to consume tiles.

Design:
- Spatial tile key on a stable world-space grid (e.g. power-of-two metres;
  explicit tile IDs, not array positions).
- Merge every vegetation type (tree variants, shrubs, flowers, grass) in a
  tile into one aggregate hierarchy/proxy; keep per-model prototypes for the
  mid tier.
- Serialize voxel/hierarchy payloads to a versioned binary file with
  checksum, dimensions, identity and dependency hashes.
- Runtime LRU paging between disk and VRAM/RAM with a system-aware budget;
  tiles stream in before entering the camera radius and remain until outside
  the retention ring. No visible hole when a tile is pending.

Acceptance:
- CPU round-trip tests for tile identity, cross-model aggregation, checksum,
  corruption rejection, deterministic output.
- Runtime test: moving away and back reuses/streams tiles without duplicate
  entities or holes.
- Cooked and uncooked Alpine runs agree.

### Stage 6 — Animated LOD crossfades, wind and coverage-aware filtering (NOT STARTED)

Files/owners:
- `src/demi/runtime/render/BgfxRenderer3DAnimation.cpp`
- `src/demi/runtime/render/bgfx3d/PreparedMeshDraw3D.*`,
  `MeshSurface3D.h`, `BgfxRenderer3DModelLod.cpp`
- `src/demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.*`,
  `FoliageBrickBindings3D.*`, foliage shaders.
- `src/demi/runtime/render/bgfx3d/shaders/mesh_wind.sh` or a voxel wind variant.

Design:
- Animated LOD crossfade: keep two dynamic pose caches per entity during the
  transition band; sample both models on the same clip time, apply
  complementary dither; keep discrete fallback when clips are missing or
  timelines differ.
- Wind: add time/wind uniforms to foliage bindings and displace voxel hit
  positions in the shader with a bounded, deterministic wind field; ensure
  shadow and color agree.
- Coverage-aware filtering: accumulate occupancy and color with coverage
  weighting/smoothing so voxel bricks do not overfill thin foliage; expose
  coverage in the GPU brick format if needed.

Acceptance:
- Existing animation scaling/LOD tests updated and passing; new animated
  crossfade regression.
- Foliage voxel GPU tests for coverage/wind determinism; RTX capture shows no
  LOD pop and same/better visual density.

### Stage 7 — Voxel GI / SSILVB (NOT STARTED)

Files/owners:
- New `src/demi/runtime/render/bgfx3d/VoxelGiClipmap3D.{h,cpp}`,
  `ScreenSpaceIndirect3D.*` (names to be finalized).
- `src/demi/runtime/render/BgfxRenderer3D.cpp` pass ordering,
  `BgfxRenderer3DWater.cpp` optical capture,
  `src/demi/runtime/render/bgfx3d/shaders/demi_surface_lighting.sh`,
  `PostProcessRenderer3D.*`.
- Reuse `OpaqueSceneCapture3D` analytic depth/color and `SceneLightBuffer3D`.

Design:
- Near-field screen-space indirect light with visibility bitmasks
  (SSILVB-style) consuming last frame's lit surfaces.
- Far-field camera-centred voxel clipmap built from terrain and cooked foliage
  opacity volumes; trace cones through it and accumulate sun/sky/canopy
  scattering.
- Composite near bounce and far voxel light where the near field is open;
  stabilize with temporal reprojection/clamping; no hardware RT dependency.

Acceptance:
- Vulkan readback tests for a known enclosed/open scene showing occlusion and
  bounce contribution, no NaN, deterministic seeds.
- Performance capture at 2560×1440 on RTX 3070 Ti / Radeon 680M with the
  GI on/off comparison and identical geometry counts.

### Stage 8 — Final qualification (NOT STARTED)

- Repeat 2560×1440 (and 4K) moving-camera captures on RTX 3070 Ti and
  Radeon 680M with one engine instance, no builds running.
- Record FPS median/p5/p95/min, frame interval, CPU scopes, GPU views, draw
  and triangle counts, foliage residency, shadow counts, and the exact
  binary/config/resolution.
- Update `docs/foliage-volume-rendering.md`,
  `docs/gpu-foliage-migration.md`, `docs/subsystem-map.html` and all website
  documentation affected by public authoring changes.
- Run full focused regression set, all example validations and
  `git diff --check`.

## 5. Architecture invariants and compatibility rules

1. Authored `World` and deterministic gameplay stay CPU-authoritative.
   Renderer caches never mutate authored data and are invalidated by registry
   identity, order revision, content revision, source edits and world
   replacement.
2. Stable IDs remain strings in authored JSON; native handles never enter
   scenes, packages, saves or Lua.
3. Every GPU path has a bounded budget and deterministic fallback/behavior;
   Noop and unsupported backends must still compile and pass tests.
4. Every frame-critical change is measured with the runtime profiler; do not
   replace measurements with FPS alone.
5. Shared systems are fixed at the shared boundary (e.g. all UI node lookups,
   all asset registry loads, all entity service lookups), not per call site.

## 6. Known uncertainties and corrected findings

- **Corrected:** the pinned bgfx DOES expose compute shaders, storage buffers,
  indexed/non-indexed indirect draw and indirect draw count. Exact public API:
  `bgfx::createProgram(ShaderHandle _csh, bool)`,
  `bgfx::createIndirectBuffer`, `bgfx::submit(ViewId, ProgramHandle,
  IndirectBufferHandle, start, num, ...)` and the indirect-count overload with
  an `IndexBufferHandle`, plus `BGFX_BUFFER_COMPUTE_READ/WRITE/READ_WRITE`
  and `BGFX_BUFFER_DRAW_INDIRECT`. The 32-byte command layout is written by
  `bgfx_compute.sh`'s `drawIndexedIndirect`. So Stage 3 does not require
  modifying the bgfx dependency. Caveats: `BGFX_CAPS_DRAW_INDIRECT` requires
  Vulkan `multiDrawIndirect` + `drawIndirectFirstInstance`; the Noop backend
  advertises caps but executes nothing; there is no buffer readback API.
- The water-enabled foliage/opaque-plan fallback (Stage 1.5) is not yet
  root-caused.
- Software Vulkan numbers are not hardware evidence; compare RTX and Radeon
  captures separately.
- The reference video is 640×360/30 fps; its runtime resolution, hardware and
  frame rate cannot be established from the video alone. Our performance
  claims come only from our recorded captures.
- Four parallel explore reports were received (Stages 2/3, 5, 6 and 7). Their
  concrete file/function designs are summarized in the corresponding stage
  sections; Stage 2 is now unblocked with no bgfx source modification needed.

## 7. Status log

- 2026-12-23 — Commit `5935c181`: regional water, Poly Haven green Tree Small
  02 + Island Tree 02, rolling green hills, denser grass/understory, dithered
  model/foliage crossfades, on-demand foliage tile residency/free-list/LRU,
  16³ aggregates, 22.91 GiB admission budget, moving-camera 2560×1440 profiler,
  HTML subsystem map. 25 affected tests pass.
- 2026-12-23 — All four parallel explore reports returned: Stage 2/3 GPU
  culling/indirect backend seams, Stage 5 world tiles/paging, Stage 6
  animated LOD/wind/coverage and Stage 7 voxel GI/SSILVB. Designs are captured
  in the stage sections above. Stage 5A `FoliageTileAsset` codec implemented and
  tested.
- 2026-12-23 — Stage 1 shadow-extraction-reuse implemented and verified
  (`ShadowCasterCache3D`, reusable foliage selection preparation, parity tests).
  Committed with this document; 30 affected + 4 smoke tests pass.
- 2026-12-23 — Stage 2 backend GPU buffer/compute/indirect capability
  implemented (`GpuBufferHandle`, compute programs, `ComputeDispatch`,
  `GpuInstancedDraw`, `GpuMesh3D::drawGpuInstanced`, three compute shaders).
  Vulkan offscreen compute-to-draw readback test added; 6/6 targeted tests
  pass.

- 2026-12-23 — Reproduced the Stage-3 kernel scaling issue and replaced its
  single-workgroup scan with parallel compaction. Added persistent GPU ownership
  for the fully distant single-surface static cohort, CPU/GPU pixel parity and
  lifetime tests, and an isolated historical-kernel benchmark. Diagnosed and
  fixed Stage 1.5's transparent-continuation counter overwrite. Stage 3 remains
  explicitly partial; near transitions, shadows and canopy traversal are not
  being represented as GPU-migrated.

### Stage 3 scoped qualification — 2026-12-23

RTX 3070 Ti Laptop, 8,192 MiB, NVIDIA 615.78.08, explicit NVIDIA Vulkan ICD,
Release native runtime, VSync/requested 60 FPS, 2560×1440, identical private-copy
30-second orbit and scene. Final controls use the same binary and differ only
in `DEMI_GPU_INSTANCE_CULL=0/1`. No build or second engine ran during timing.

| Metric | CPU control | GPU far cohort |
| --- | ---: | ---: |
| Median FPS | 21.65 | 24.86 |
| p5 FPS | 17.45 | 19.44 |
| Median frame interval | 46.19 ms | 40.23 ms |
| p95 frame interval | 57.32 ms | 51.43 ms |
| CPU render preparation | 38.73 ms | 32.81 ms |
| View extraction | 14.85 ms | 11.46 ms |
| Mesh submission | 12.02 ms | 9.35 ms |
| GPU frame | 23.27 ms | 24.83 ms |

This pair improves median FPS by 14.8% and p95 interval by 10.3%. GPU work
increases; the benefit comes from less CPU extraction/submission. This is a
small set of controlled captures, not a 60 FPS guarantee or full Stage 3 closure.
The earlier same-binary pair gave 21.35 → 24.99 FPS, consistent in direction.
The enabled run peaks at 55 ready GPU sources, 806,691 source records and
116,166,144 bytes of instance buffers. Steady frames upload zero source records;
a typical main view issues 162 dispatches for 54 sources, not a cumulative
counter described as per-frame work. Foliage selection remains active with water:
30,075 peak VoxelTile selections versus 30,044 in the control.

Evidence:
- `/tmp/demi-stage3-final-off.{csv,json,log,txt}`
- `/tmp/demi-stage3-final-on.{csv,json,log,txt}`
- `/tmp/demi-stage3-compaction-scaling.csv`
- `/tmp/demi-stage3-visual-off.png`, `/tmp/demi-stage3-visual-on.png`

Separate 10-second visual runs confirm ground cover, canopy, sky and water are
rendered with either path. They are not frame-aligned pixel comparisons or
performance controls. Existing thin vertical sky artifacts appear in both;
this work does not claim overall reference visual parity. GPU readback fixtures
provide the exact CPU/GPU pixel comparisons. The orbit tool's screenshot loop
also had a Python local-import error hidden by a broad exception handler. CSV
import is now module-scoped, capture reads only the trace tail, and capture
errors are reported instead of silently discarded. Timing controls above
precede that screenshot-tool correction; their unused screenshot option did
not perform image capture.

Verification:
- Nine focused Debug tests pass: GPU instance compaction, compute-to-draw,
  renderer3d, scene visibility, opaque instance plan, GPU resources, render
  commands, foliage voxel CPU and foliage voxel Vulkan readback.
- Both new/affected compute readback tests pass in Release, including twelve
  fixed-seed camera variations and the native water counter regression.
- Release editor/runtime rebuild; Alpine validates 208 files with no diagnostics.
- Three of four broader smoke targets pass. `demi-dungeon-example-smoke` fails
  its pre-existing regex expecting `enemies=7`; the unchanged project prints
  `enemies=10`. The unmodified Dec-17 Debug runtime reproduces that output, so
  this is not introduced by GPU culling. Its unrelated expectation is left
  untouched. This is explicitly not a full green repository gate.
- `git diff --check` is clean.

Reproduce the scene control (omit `--screenshot` for timings):

```sh
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/nvidia_icd.json DISPLAY=:0 \
  DEMI_GPU_INSTANCE_CULL=0 python3 scripts/profile_foliage_orbit.py \
  --width 2560 --height 1440 --seconds 30 --output /tmp/stage3-control
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/nvidia_icd.json DISPLAY=:0 \
  DEMI_GPU_INSTANCE_CULL=1 python3 scripts/profile_foliage_orbit.py \
  --width 2560 --height 1440 --seconds 30 --output /tmp/stage3-gpu
```

Reproduce the isolated historical-kernel comparison without retaining a second
production implementation:

```sh
git show 4fd44ac4:src/demi/runtime/render/bgfx3d/shaders/cs_demi_instance_cull.sc > /tmp/serial-cull.sc
./build/linux-debug/_deps/bgfx-build/cmake/bgfx/shaderc \
  -f /tmp/serial-cull.sc -o /tmp/serial-cull.bin --type compute \
  --platform linux -p spirv -i build/linux-debug/_deps/bgfx-src/bgfx/src
cmake --build --preset linux-release --target demi-gpu-instance-compaction-benchmark
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/nvidia_icd.json \
  ./build/linux-release/demi-gpu-instance-compaction-benchmark /tmp/serial-cull.bin
```


### Stage 3 continuation — shadow eligibility and persistent canopy preparation (2026-12-24)

Implemented:
- The compute culler now accepts the cascade receiver hull: eight outward
  planes and a camera-relative origin. Its float evaluation uses conservative
  roundoff padding against the CPU double-intermediate hull test, avoiding
  false-negative casters in translated scenes. Frustum and authored distance
  culling remain independent of shadow LOD selection.
- `settledLowModelDistance3D` shares the ownership boundary: ordinary color
  retains its existing transition band, while shadows switch discretely at
  the low-model threshold. A finite shadow sampling floor that already selects
  the low model gives the GPU stream a zero minimum distance. Near and medium
  casters remain on the existing CPU path when that floor does not apply.
- A view selection now carries its minimum distance explicitly; it is not
  reinterpreted using the main-view cutoff during GPU submission.
  `PreparedInstanceView3D` includes the shadow floor in its reuse key.
- `DEMI_GPU_SHADOW_CULL=0` keeps shadow submission on the CPU for controls;
  it does not disable the existing color GPU path. Capability and source
  eligibility fallbacks still apply. The existing per-source stream is reused
  across views, not allocated once per cascade.
- Shadow indirect visibility is GPU-owned. Per-view dispatch/source gauges and
  `Renderer3D.shadow_triangle_count_gpu_owned` distinguish that state from
  CPU-known triangle totals.

The larger measured improvement came from a redundant canopy preparation loop.
World transforms and bounding spheres for every foliage placement were rebuilt
once per presentation even though their inputs had not changed. The cache now
survives presentation boundaries and invalidates on hierarchy/prototype/content
replacement, owner pose, mesh size or world replacement. Camera-dependent
coverage/tier decisions still refresh when their projection/position changes.
A stationary camera can retain those decisions too. The new
`Renderer3D.foliage.transform_preparations` gauge reports actual rebuilds.

Validation extends Vulkan readback with receiver-hull rejection, translated
hulls, independent LOD origins and clearing hull state between views. Another
regression queues four compute/draw/copy views using the same source, counter,
compacted stream and indirect command before advancing the frame; each image
matches its CPU cascade reference. CPU tests cover shadow-floor policy,
view-cache invalidation when the floor changes, cross-presentation reuse and
owner-pose invalidation of the canopy preparation cache.

Native before/after evidence: RTX 3070 Ti Laptop, NVIDIA Vulkan, Linux Release,
2560×1440, VSync/requested 60 FPS, same 30-second Alpine orbit. No concurrent
build or second engine during each capture.

| Metric | Baseline 43abc4c4 | Candidate | Repeat |
| --- | ---: | ---: | ---: |
| Median FPS | 23.68 | 28.31 | 28.07 |
| Median frame interval | 42.23 ms | 35.32 ms | 35.63 ms |
| p95 frame interval | 55.37 ms | 46.84 ms | 47.03 ms |
| Shadow CPU scope | 17.14 ms | 12.35 ms | 12.51 ms |
| View extraction | 11.84 ms | 7.01 ms | 7.15 ms |
| Mesh submission | 9.49 ms | 9.15 ms | 9.25 ms |
| GPU frame | 25.24 ms | 25.63 ms | 25.68 ms |

Both candidate runs improve median FPS by about 19%, and p95 interval by about
15%. This is not a GPU-shadow speedup claim: the Alpine eligible ground-cover
batches do not cast shadows, and `gpu_far.shadow_dispatches` is zero throughout.
The measured gain comes from reusing canopy transform/bounds preparation;
steady frames report zero rebuilds. Ordinary GPU shadow support is qualified
by the synthetic caster readback/parity tests, not by this scene's FPS.
GPU frame cost is essentially unchanged/slightly higher across these runs;
60 FPS is still not reached. Canopy GPU hierarchy traversal, near geometry,
full GPU LOD classification and GI remain open.

Local evidence:
- `/tmp/demi-stage3-shadow-baseline.{csv,json,log,txt}`
- `/tmp/demi-stage3-shadow-candidate.{csv,json,log,txt}`
- `/tmp/demi-stage3-shadow-repeat.{csv,json,log,txt}`

Continuation verification: nine focused Debug targets pass; the Vulkan
compaction/cascade and foliage cache tests also pass in Release. The optimized
editor/runtime rebuild and Alpine validation (208 files, no diagnostics) pass.
Three of four smoke targets pass; the already-recorded
`demi-dungeon-example-smoke` still fails its stale `enemies=7` regex against
`enemies=10`. It is not modified here. `git diff --check` is clean. Existing
Empires/networking/readme work in the user's worktree is preserved.

### Canopy continuation — persistent voxel instances (2026-12-24)

Settled per-tree voxel rendering now shares the existing GPU compactor rather
than constructing per-tree CPU draws for every cascade and color view.

- Static world-space voxel-box matrices and bounding spheres are uploaded once
  per source content/owner/mesh-size revision. Entries own the source, compacted
  stream, counter and indirect command; world replacement and source retirement
  release them. The world and authored placements remain CPU-authoritative.
- The CPU partitions tier ownership once per presentation, shared by cascades
  and color. Selected aggregate nodes stop descent; source/voxel transitions
  retain the existing dither band and underlying geometry. Settled voxel copies
  set one bit each in a selection mask over the immutable source population.
- Unchanged masks retain their GPU buffer. Changed masks publish an immutable
  replacement, with backend-deferred retirement, so another queued camera
  cannot overwrite an earlier view's ownership before it executes.
- A conservative cell-root sphere rejects entire sources before dispatch.
  Compute then applies the mask, the exact renderer projection and conservative
  receiver hull per tree, compacts matrices, and writes the indirect command.
  Each cascade reuses the same bounded output allocation in ordered views.
- Submission carries one cohort descriptor per source, with the original
  prototype atlas brick, tint, roughness, volume shader and hit-surface depth.
  It performs no per-tree matrix packing or visible-count readback.
- `DEMI_GPU_FOLIAGE_CULL=0` selects the CPU canopy path for matched controls.
  `DEMI_GPU_SHADOW_CULL=0` keeps canopy shadows on CPU submission too, while
  retaining color acceleration. Compute for all cell cohorts precedes voxel
  draws within each view, avoiding per-cell graphics/compute alternation.
  Missing capabilities or failed buffer/mask admission retain CPU rendering.
  This is a staged migration: hierarchy traversal, projected-error classification,
  aggregate residency, near geometry and transitions remain CPU work. GPU
  hierarchy descriptors, GPU tier decisions and GI are not implemented here.

New diagnostics distinguish candidate populations from CPU-known visibility:
`Renderer3D.foliage.gpu_voxel_candidates`, `gpu_voxel_sources`,
`gpu_source_records`, `gpu_bytes`, `gpu_shadow_dispatches`, per-view
`gpu_sources`/`gpu_dispatches`, and `tier_partitions`. The existing voxel and
represented-instance counts cover CPU-submitted records; GPU candidate counts
must not be interpreted as exact visible trees or triangles. The combined
shadow triangle-ownership flag includes canopy indirect draws.

Correctness coverage includes real Vulkan voxel images versus CPU submission
for asymmetric/hollow source volumes, rotated/scaled trees, different camera
projections, translated worlds, receiver hulls, owner/size edits, authored cull
limits, source edits, coarse cell rejection and retirement. Compactor readback
checks sparse, empty and tail-workgroup masks plus four queued views with
changing immutable masks. The voxel GPU fixture also compares indirect color
and analytic-depth output with the established volume path.

The first integration dispatched every resident cell into every cascade. It
reduced CPU mesh submission from 9.61 to 2.18 ms but increased median GPU time
from 25.27 to 32.97 ms on the reference orbit. Per-view diagnostics exposed
1,008 median shadow compute dispatches. Retaining conservative root rejection
before fine GPU culling avoids that unnecessary work; this coarse CPU test is
intentional until hierarchy traversal itself moves to the GPU.


Canopy timing qualification before the visual continuation: Linux Release,
NVIDIA Vulkan / RTX 3070 Ti Laptop (driver 615.78.08, 8 GiB), 2560×1440,
VSync/requested 60 FPS, matching 30-second Alpine orbit. Captures had no
concurrent build or second engine; screenshot runs are separate.

| Metric | Before this canopy step | GPU canopy | Repeat |
| --- | ---: | ---: | ---: |
| Median FPS | 26.21 | 32.96 | 35.33 |
| Median frame interval | 38.16 ms | 30.34 ms | 28.30 ms |
| p95 frame interval | 51.56 ms | 39.63 ms | 38.77 ms |
| Shadow CPU scope | 13.12 ms | 10.67 ms | 10.94 ms |
| View extraction | 7.70 ms | 5.78 ms | 5.94 ms |
| Mesh submission | 9.61 ms | 1.31 ms | 1.31 ms |
| GPU frame | 25.27 ms | 29.81 ms | 27.88 ms |

A same-binary `DEMI_GPU_FOLIAGE_CULL=0` control gives 26.92 median FPS,
13.17 ms shadow CPU, 9.58 ms submission and 26.32 ms GPU frame. The GPU canopy
path improves total throughput but still adds GPU dispatch/draw overhead; it
has not reached the 16.67 ms budget. Median color submission has 44 canopy
cohorts and the four shadows total 132 compute dispatches. Peak persistent
canopy buffers are 13,959,776 bytes, separate from the shared brick atlas.

Local evidence: `/tmp/demi-canopy-baseline.*`, `/tmp/demi-canopy-candidate.*`
(the rejected all-resident-cell dispatch), `/tmp/demi-canopy-coarse.*`,
`/tmp/demi-canopy-batched.*`, `/tmp/demi-canopy-final.*`, and
`/tmp/demi-canopy-cpu-control.*`.

### Moving-camera visual fixes

The user's visual follow-up exposed two concrete color-instability defects.
Fractional voxel coverage could round to zero even though zero disables
shader dithering and means fully opaque. Fractional coverage now stays strictly
inside the dither interval; a moving-camera regression sweeps the start of the
band. Also, a ray that immediately hit an occupied entry cell used the view ray
as its shading normal. It now uses the actual entry-slab face. Vulkan normal
readback checks that this face retains the same world normal from two camera
positions. Interior DDA boundary hits retain their existing face normals.

The floating Alpine river and unresolved ripple stripes are addressed in the
[water rendering continuation](terrain-water-rendering-design.md#regional-visual-continuation-2026-12-24).
These fixes do not add temporal antialiasing, filtered voxel density, or GI.

Final visual qualification after those fixes: the same 30-second 1440p Release
orbit reports 36.14 median FPS, 27.67 ms median interval, 36.31 ms p95 interval,
10.74 ms shadow CPU, 5.86 ms extraction, 1.25 ms mesh submission, and 27.47 ms
GPU frame. This capture includes the corrected river authoring and shading,
so the earlier same-binary CPU control remains the narrower GPU-path comparison.
The 60 FPS target is still open; the remaining GPU frame cost and CPU hierarchy/
tier ownership are explicit follow-up work.

Evidence: `/tmp/demi-canopy-qualified.{csv,json,log,txt}`. A separate native
visual run, excluded from timing, is `/tmp/demi-canopy-visual-fixed2.png`.
The river now sits within the carved banks rather than above the surrounding
terrain. Thin vertical sky lines also visible in earlier control captures
remain outside this continuation; these changes do not claim all visual
artifacts or foliage sampling aliasing are solved.

Final checks: 11 focused Debug targets and five Release targets pass, including
Vulkan image/depth/mask/normal readback, water draw/phase tests and the example
river-bank regression. The Alpine source was reimported through `demi asset
reimport`, updating its manifest fingerprint; validation checks 208 files with
no diagnostics. The Release editor/runtime were rebuilt and the runtime was
relaunched for each capture. `git diff --check` passes. This is a focused gate,
not a full-suite result; the unrelated Dungeon smoke mismatch recorded above
was not changed. Existing user networking/Empires/documentation work remains
untouched.
