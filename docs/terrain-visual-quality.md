# Terrain and foliage visual-quality qualification

2026-10-31, Linux Release. This pass addresses material and source-art defects;
it does not claim Unreal-equivalent rendering or change the engine's lightweight
3D capability boundary.

## Diagnosis and references

The grass glTF declared `alphaMode: MASK`, but its diffuse PNG was RGB: there was
no alpha channel to discard. About 79% of the atlas was black background. This
made background portions of the grass geometry render as black triangles.
Lighting adjustments alone could not correct that source-data problem.

The original opacity map was retrieved from the official
[Poly Haven asset](https://polyhaven.com/a/grass_medium_01) file API, using the
published 2K PNG URL and verifying MD5 `0810166131307c1094d37e73a8490542`.
Provenance is retained in the grass source's `SOURCES.json`, with the existing
CC0 licence. Blender packed the original opacity into RGBA albedo; the model
retains all 7,830 triangles, with triangle positions matching the previous source
to 1e-6 metres. Export keeps MASK mode instead of accepting Blender's automatic
BLEND conversion, so depth writing and instancing remain available.

The lighting approach is informed by
[Epic's foliage shading model description](https://dev.epicgames.com/documentation/en-us/unreal-engine/shading-models-in-unreal-engine)
and [NVIDIA's Crysis vegetation chapter](https://developer.nvidia.com/gpugems/gpugems3/part-iii/rendering/chapter-16-vegetation-procedural-animation-and-shading-crysis).
Thin leaves benefit from a separate transmitted-light approximation. Demi's new
scalar model is much narrower than those engines' complete rendering systems.

## Shared engine changes

- `MaterialSurface` owns `foliage_transmission` (default 0) and
  `ambient_occlusion_strength` (default 1), both validated in [0,1]. The Material
  editor exposes them; imported materials can retain their texture bindings and
  receive Mesh Renderer `material_properties` overrides.
- Built-in PBR meshes orient enabled foliage normals toward the viewer and add
  an albedo-colored, view-dependent backlighting term. Shadow visibility is
  respected. This is not refraction, opacity, full subsurface transport or GI.
  AO strength affects ambient lighting only. GPU terrain arrays pack AO strength;
  foliage transmission uses the explicit ordinary-mesh fallback on terrain.
- Imported glTF MASK albedo mips filter linear color with alpha weighting, then
  adjust mip alpha coverage against the authored cutoff/base-alpha factor.
  The unchanged base image and ordinary color/data/normal/BLEND policies retain
  their contracts. Coverage preservation is limited by mip quantization; there
  is no promise of exact subpixel silhouettes or model-LOD crossfading.
- `MeshInstanceBatch3D` compares and hashes complete override values rather than
  splitting identical override sets by component address. Source values remain
  immutable during submission; different values still form different groups.

## Example/source changes

The near grass now uses the restored opacity and neutral white mesh tint. Its
material overrides enable leaf transmission, reduce normal perturbation and
provide AO control. The tree also uses neutral mesh tint. Ground tint and ambient
intensity were calibrated, the exposed-rock material now uses the installed pale
Marble Cliff 05 maps, and snow now uses the installed Snow 02 maps instead of a
flat scalar surface. These are source/material changes, not terrain geometry or
collision changes. The package installations remain unchanged.

The distant grass card was rebaked at 1024px with alpha preserved. At identical
bake resolution/framing, the unrepaired source produced 71,536 covered pixels,
including 11,273 near-black covered pixels. The corrected source produced 47,981
covered pixels and zero near-black covered pixels. Here covered means alpha >127;
near-black means all RGB channels <16. Those metrics concern the albedo bake,
not final lit scene brightness. Foliage density was not increased to hide the bug.

Reproducible background tools:

- `scripts/art/restore_gltf_opacity.py` connects the original opacity and exports
  packed RGBA glTF while retaining cutout semantics.
- `scripts/art/bake_albedo_impostor.py` bakes albedo/alpha without directional
  lighting, AO or normal-map shading. The existing cluster bake helper also
  preserves its source material's alpha graph rather than replacing it with
  opaque emission.

Use ordinary asset import/reimport afterward. Generated/cooked outputs were not
hand-edited. Raw diffuse/opacity inputs and their provenance remain source data.

## Matched maximized capture

NVIDIA RTX 3070 Ti Laptop GPU, driver 615.71.09, Vulkan, Release. Same opening
camera and default dock layout; 5120 x 2742 maximized window, 2732 x 1710 terrain
viewport. Each capture lasted 100 seconds; values use the last 500 frames.

| Scope | Before median / p95 | Final median / p95 |
| --- | ---: | ---: |
| Frame interval | 19.275 / 20.420 ms | 19.417 / 20.519 ms |
| Editor CPU frame | 18.870 / 20.030 ms | 19.005 / 20.054 ms |
| Viewport CPU | 16.700 / 17.709 ms | 16.861 / 17.722 ms |
| GPU | 12.522 / 14.199 ms | 14.489 / 15.295 ms |

Frame time was effectively unchanged in these single matched captures; GPU work
increased. This is a quality/cost measurement, not a speedup claim or universal
FPS guarantee. The final masks show actual grass silhouettes instead of black
polygon backing. The coarseness of the landscape, repetitive composition, limited
indirect lighting and discrete vegetation LOD appearance remain visible gaps.
Regional normal filtering was inspected but left unchanged; changing its
footprint requires separate seam/morph and biome-rule qualification.

Local evidence: `/tmp/demi-quality-before.png`, `/tmp/demi-quality-final.png`,
`/tmp/demi-quality-before.csv`, `/tmp/demi-quality-final.csv`. The intermediate
lighting-only capture still showed the black polygons and was not accepted as
the final result.

## Verification

- All 87 selected material/texture/terrain/editor/render checks pass with current
  sources. The broader run found a material-set fixture using only authored
  manifests; it now uses the normal package-aware registry and passed its rerun.
  This is not a full repository test run.
- Added tests cover parameter domains, uniform values, AO packing, equivalent
  override batching, cutout color/coverage filtering, and imported material
  cutoff handling. Existing shader variants compile for GLSL, GLES and SPIR-V.
- All four visible desktop terrain E2E scenarios pass using the unattended
  in-engine camera route. No desktop input injection is required.
- Project validation checked 203 files without diagnostics; `git diff --check`
  is clean. The previously documented headless E2E limitation is not qualified
  by these visible tests.

```sh
cmake --build --preset linux-release --target demi-editor demi
ctest --test-dir build/linux-release --output-on-failure \
  -R 'terrain|material|texture-library2d|opaque-instance-plan|editor.*hierarchy|editor-scene-view-state|editor-asset-workflow|bgfx-renderer3d|scene-visibility3d|bgfx-gpu-resources|bgfx-graphics-device'
./build/linux-release/demi validate examples/terrain_3d
./build/linux-release/demi test linux --project examples/terrain_3d --timeout 300
```

## Foliage regression correction (2026-12-23)

Review of `5f3fb8ae` and its hierarchical-foliage prerequisites found that
regional canopy demand unconditionally replaced prepared placement hierarchies
with synthetic populations. Dividing ten million trees by the demanded cell
count did not make their geometry regional: every cell received the same
hardcoded 5,120 m square at local Y=-64, independent of terrain heights, biome
rules, cell dimensions and actual source materials. Already-published cells also
ignored changes to that synthetic count.

The preceding visibility shortcut discarded generated batches based on their
origin's distance (256 m), rather than their individual copy bounds. This could
remove nearby trees in a large cell. Its proxy replacement used untextured cards,
not the palette's trees; proxy selection also mixed world camera coordinates
with cell-local placement coordinates.

Normal regional demand now retains its prepared hierarchy and renders ordinary
instanced foliage with authored materials, model LOD and per-copy culling.
Prepared placement hierarchies do not also submit proxy cards. Explicit native
synthetic demands remain experimental probes; their counts and tier names are
not evidence of a production voxel forest or ten-million-tree rendering quality.
This correction restores source rendering; it does not qualify the reference
video's quality or performance.

Two additional defects in the last commit were corrected: appending parent
prototype representatives no longer invalidates child iterators, and combined
wind bending/flutter is bounded by the documented `wind_strength` displacement
used for visibility. The four wind shape controls are documented in the public
Materials page and covered for defaults, parsing and invalid domains.

Focused Debug checks: renderer3d, scene visibility, foliage hierarchy, vegetation
world, regional terrain streaming and material asset tests all pass (6/6).
The Alpine project validates 206 files without diagnostics. Shader generation
completed in Debug and Release. This is not a full repository test gate.

The rebuilt Release editor completed the 130-second ground-flight probe on
Vulkan with a fixed 4,544 × 2,054 Game View. All five route phases were present;
outbound movement retained a median 74 vegetation cells and examined 106,623
instance candidates. GPU time was 20.92 ms median / 24.52 ms p95 outbound;
game CPU work was 24.44 / 38.47 ms. These are one current-build capture, not a
matched speedup comparison or evidence of meeting the 165 Hz target. Synthetic
population and proxy tile gauges stayed zero throughout.

The inspected settled-route frame visibly contains foreground grass and valley
trees. That initial capture also showed a separate magenta sky/HUD color defect,
so it was not accepted as an overall visual-quality pass. The follow-up below
addresses that defect. Local evidence: `/tmp/demi-foliage-restored-view.png`,
`/tmp/demi-foliage-restored.png`, `/tmp/demi-foliage-flight.csv`,
`/tmp/demi-foliage-flight.json`, and `/tmp/demi-foliage-flight.log`.

## Neutral presentation and sky color correction (2026-12-23)

The shared post-process shader applied ACES to every MSAA/render-scale resolve,
even when no post effects were enabled. Its GLSL matrix constructors transposed
the intended RGB transforms, and its rational fit used an overwritten numerator
as the denominator input. This severely reduced green in bright neutral colors,
including the already tone-mapped panorama and white HUD text.

Neutral presentation now copies display colors after any independently enabled
underwater attenuation. Enabled color grading uses explicit RGB row dot products
and computes numerator and denominator from the same unmodified input. No
material, sky image or HUD authoring changes are required.

The new `demi-post-process3d-tests` renders eight RGBA swatches through the actual
compiled shader on an offscreen Vulkan device and reads their pixels back. It
covers absent/default post effects, reference ACES output at +0.5 EV, and a
neutral camera following a graded camera. Before the fix a neutral 32/32/32
swatch returned red=5 instead of 32; that regression now passes. All four focused
Debug checks pass: post-process3d, bgfx-renderer3d, opaque-scene-capture3d and
water-surface-renderer3d. This is not a full repository gate.

The pixel-readback regression also passes in Release. A freshly launched Release
editor on Vulkan shows the Alpine panorama with blue-gray sky, neutral clouds
and white HUD text; foreground grass and valley trees remain visible. The
130-second ground-flight probe exercises the same five-phase route and fixed
4,544 × 2,054 Game View as the earlier capture. Evidence:
`/tmp/demi-sky-fixed-view.png`, `/tmp/demi-sky-fixed-flight.png`,
`/tmp/demi-sky-fixed-flight.csv`, `/tmp/demi-sky-fixed-flight.json` and
`/tmp/demi-sky-fixed-flight.log`. This resolves the magenta cast, without
qualifying the broader foliage-reference quality or 165 Hz performance target.
