#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/bgfx3d/FoliageTileHierarchy3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVolumeRenderer3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include "demi/runtime/render/bgfx3d/PreparedInstanceView3D.h"
#include "demi/runtime/render/bgfx3d/SceneVisibility3D.h"
#include "demi/runtime/scene/components/3dcomponents/MeshInstances3DComponent.h"
#include "demi/runtime/scene/components/3dcomponents/MeshRendererComponent.h"
#include "demi/runtime/scene/components/3dcomponents/Transform3DComponent.h"
#include "demi/runtime/scene/model/World.h"
#include "demi/runtime/terrain/TerrainScatterBatches.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <limits>
#include <thread>

using namespace demi::runtime;
using namespace demi::runtime::render;

namespace {
FoliageVoxelVolume3D solid() {
  FoliageVoxelVolume3D volume;
  volume.bounds = {{0, 0, 0}, {2, 1, 1}};
  volume.cellSize = 1;
  volume.geometricError = std::sqrt(3.F);
  volume.dimensions = {2, 1, 1};
  volume.cells = {0xff20a040U, 0xff20a040U};
  return volume;
}
void surfaceAndOpacity() {
  std::array<GpuMeshVertex3D, 4> quad{{{0, 0, 0, 0, 1, 0, 0xffffffffU, 0, 0},
                                       {1, 0, 0, 0, 1, 0, 0xffffffffU, 1, 0},
                                       {1, 0, 1, 0, 1, 0, 0xffffffffU, 1, 1},
                                       {0, 0, 1, 0, 1, 0, 0xffffffffU, 0, 1}}};
  const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
  PreparedTexture2D image;
  image.width = 2;
  image.height = 1;
  image.rgbaMipBytes = {std::byte{0},   std::byte{255}, std::byte{0},
                        std::byte{255}, std::byte{255}, std::byte{0},
                        std::byte{255}, std::byte{0}};
  const std::array<FoliageVoxelSurface3D, 1> surfaces{
      {{.albedo = &image, .alphaCutoff = .5F, .masked = true}}};
  const auto volume = voxelizeFoliage3D(quad, indices, {}, surfaces, 16);
  assert(volume);
  bool occupied = false;
  for (unsigned z = 0; z < volume->dimensions[2]; ++z) {
    for (unsigned x = 0; x < volume->dimensions[0]; ++x) {
      const auto color = volume->at(x, 0, z);
      if (color) {
        occupied = true;
        assert(x < 8);
        assert(color == 0xff00ff00U);
      }
    }
  }
  assert(occupied);
  auto invalid = indices;
  invalid[0] = 100;
  assert(!voxelizeFoliage3D(quad, invalid, {}, surfaces, 16));
  quad[0].x = std::numeric_limits<float>::quiet_NaN();
  assert(!voxelizeFoliage3D(quad, indices, {}, surfaces, 16));
  std::stop_source cancellation;
  cancellation.request_stop();
  quad[0].x = 0;
  assert(!voxelizeFoliage3D(quad, indices, {}, surfaces, 16,
                            cancellation.get_token()));
}
void actualPlacementHierarchy() {
  const auto prototype = solid();
  std::vector<WorldTransform3D> transforms;
  for (unsigned index = 0; index < 64; ++index) {
    transforms.push_back(
        {.position = {float(index % 8) * 8, float(index % 4) * 3,
                      float(index / 8) * 8},
         .rotation = {0, float(index * 17), 0},
         .scale = {1, 2, 1}});
  }
  const auto hierarchy = buildFoliageTiles3D(prototype, transforms, {1, 1, 1});
  assert(!hierarchy.nodes.empty());
  assert(hierarchy.nodes.front().count == transforms.size());
  assert(!hierarchy.nodes.front().volume->cells.empty());
  std::vector<unsigned> membership(transforms.size(), 0);
  for (const auto &node : hierarchy.nodes) {
    assert(!node.volume->cells.empty());
    assert(node.geometricError >= prototype.geometricError);
    if (node.leaf) {
      for (std::size_t offset = node.first; offset < node.first + node.count;
           ++offset) {
        ++membership[hierarchy.order[offset]];
      }
    } else {
      assert(hierarchy.nodes[node.left].count +
                 hierarchy.nodes[node.right].count ==
             node.count);
    }
  }
  assert(std::all_of(membership.begin(), membership.end(),
                     [](unsigned count) { return count == 1; }));
  assert(hierarchy.nodes.front().bounds.maximum.y > 10);
}
void selectionAndLifetime() {
  BgfxGraphicsDevice graphics;
  std::string error;
  assert(graphics.initialize(
      {.api = GraphicsApi::Noop, .width = 64, .height = 64}, error));
  auto resources = createBgfxGpuResources();
  JobSystem jobs(1);
  FoliageVolumeRenderer3D renderer(*resources, jobs);
  auto volume = std::make_shared<const FoliageVoxelVolume3D>(solid());
  World world;
  Entity entity;
  entity.id = "canopy";
  entity.setComponent(Transform3DComponent{.position = {10000, 50, 20000}});
  entity.setComponent(TerrainScatterBatch{.hierarchical = true});
  entity.setComponent(MeshRendererComponent{.model = "asset://test/tree"});
  MeshInstances3DComponent instances;
  for (unsigned index = 0; index < 64; ++index) {
    instances.setTransform(
        std::to_string(index),
        {.position = {float(index % 8) * 4, 0, float(index / 8) * 4}});
  }
  entity.setComponent(std::move(instances));
  world.entities.push_back(std::move(entity));
  MeshInstancePreparation3D preparation;
  const auto begin = [&] {
    preparation.reset();
    assert(renderer.beginPresentation(
        world, preparation.worldSources(world),
        [&](std::string_view) { return volume; }, error));
    static_cast<void>(graphics.endFrame());
  };
  BgfxCameraFrame3D far;
  far.position = {10000, 50, 0};
  far.viewportWidth = 2560;
  far.viewportHeight = 1440;
  far.camera.farClip = 50000;
  std::vector<std::size_t> ordinary;
  std::vector<FoliageVolumeDraw3D> draws;
  const WorldTransform3D owner{{10000, 50, 20000}};
  const auto select = [&](const BgfxCameraFrame3D &camera) {
    draws.clear();
    return renderer.select(world.entities.front(), owner, camera, camera,
                           ordinary, draws);
  };
  begin();
  assert(!select(far)); // Source is retained while its worker prepares.
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!select(far)) {
    assert(std::chrono::steady_clock::now() < deadline);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    begin();
  }
  assert(ordinary.empty());
  assert(draws.size() == 1 && draws.front().aggregate);
  assert(draws.front().sourceInstances == 64);
  assert(renderer.statistics().selectionPreparationsThisPresentation == 1);
  assert(draws.front().transform.position.x == 10000);
  // Only the selected root tile owns a GPU brick; the other hierarchy levels
  // stay CPU-owned until a camera actually selects them.
  const auto farResidency = renderer.statistics();
  assert(farResidency.transformPreparationsThisPresentation == 1);
  assert(farResidency.nodeTierTestsThisPresentation == 1);
  assert(farResidency.copyTierTestsThisPresentation == 0);
  assert(farResidency.totalTiles > 1);
  assert(farResidency.uploadedTiles == 1);
  assert(farResidency.uploadedTiles < farResidency.totalTiles);
  assert(farResidency.tileUploadsThisPresentation == 1);

  // Static geometry is independent of the presentation/camera. Reusing the
  // same source keeps world transforms, bounds and stationary tier decisions.
  begin();
  assert(select(far));
  assert(renderer.statistics().transformPreparationsThisPresentation == 0);
  assert(renderer.statistics().selectionPreparationsThisPresentation == 0);
  auto shiftedOwner = owner;
  shiftedOwner.position.x += 8;
  draws.clear();
  assert(renderer.select(world.entities.front(), shiftedOwner, far, far,
                         ordinary, draws));
  assert(renderer.statistics().transformPreparationsThisPresentation == 1);
  assert(draws.size() == 1 &&
         draws.front().transform.position.x == shiftedOwner.position.x);
  draws.clear();
  assert(select(far));
  assert(renderer.statistics().transformPreparationsThisPresentation == 2);

  // At a distance where the root is too coarse but its children are within
  // the error threshold, only the two selected child tiles upload.
  auto midAggregate = far;
  midAggregate.position = {10000, 50, 15700};
  begin();
  assert(select(midAggregate));
  assert(ordinary.empty());
  assert(draws.size() == 2);
  assert(std::all_of(draws.begin(), draws.end(), [](const auto &draw) {
    return draw.aggregate && draw.sourceInstances == 32;
  }));
  assert(renderer.statistics().selectionPreparationsThisPresentation == 1);
  const auto midAggregateResidency = renderer.statistics();
  assert(midAggregateResidency.uploadedTiles == 3);
  assert(midAggregateResidency.tileUploadsThisPresentation == 2);

  // Closer still: each tree uses the shared per-model voxel tile (mid tier)
  // before falling back to individual source geometry.
  auto midVoxel = far;
  midVoxel.position = {10000, 50, 18400};
  assert(select(midVoxel));
  assert(ordinary.empty());
  assert(!draws.empty());
  assert(std::all_of(draws.begin(), draws.end(), [](const auto &draw) {
    return !draw.aggregate && draw.sourceInstances == 1;
  }));

  auto near = far;
  near.position = {10016, 51, 19996};
  assert(select(near));
  assert(!ordinary.empty());
  assert(draws.empty());
  const auto nearCopies = ordinary;
  begin();
  assert(select(near));
  assert(ordinary == nearCopies);
  assert(renderer.statistics().copyTierTestsThisPresentation == 0);
  auto away = far;
  away.forward = {0, 0, -1};
  assert(select(away));
  assert(ordinary.empty() && draws.empty());
  assert(renderer.statistics().copyTierTestsThisPresentation == 0);
  assert(renderer.statistics().nodeTierTestsThisPresentation == 0);
  assert(renderer.statistics().selectionPreparationsThisPresentation == 0);
  assert(select(near));
  assert(ordinary == nearCopies);

  // Directional shadow cascades share the main camera's LOD projection while
  // their own orthographic frusta differ. All four views reuse one selection
  // preparation instead of rebuilding hierarchy and per-copy tiers per cascade.
  begin();
  for (int cascade = 0; cascade < 4; ++cascade) {
    auto shadow = far;
    shadow.pass = BgfxCameraPass3D::Shadow;
    shadow.camera.perspective = false;
    shadow.camera.orthographicSize = 40.F * std::pow(2.F, float(cascade));
    shadow.position = {10000.F + float(cascade) * 10.F, 160.F, 20000.F};
    shadow.forward = {0.F, -1.F, 0.F};
    shadow.up = {0.F, 0.F, 1.F};
    ordinary.clear();
    draws.clear();
    assert(renderer.select(world.entities.front(), owner, shadow, far, ordinary,
                           draws));
    assert(renderer.statistics().selectionPreparationsThisPresentation == 1);
    assert(renderer.statistics().tierPartitionsThisPresentation == 1);
  }

  // In the narrow band after the voxel switch threshold both representations
  // are submitted: the voxel tile dissolves in over still-visible sources.
  auto transition = far;
  transition.position = {10000, 50, 18800};
  begin();
  assert(select(transition));
  assert(!ordinary.empty() && !draws.empty());
  assert(renderer.statistics().selectionPreparationsThisPresentation == 1);
  assert(std::all_of(draws.begin(), draws.end(), [](const auto &draw) {
    return !draw.aggregate && draw.sourceInstances == 1 && draw.dither > 0.0F &&
           draw.dither < 1.0F;
  }));

  // Crossing the beginning of a dissolve must never draw an opaque voxel
  // over the retained source merely because a small coverage rounds to zero.
  bool sawSmallFade = false;
  for (int distance = 800; distance <= 1300; ++distance) {
    auto boundary = far;
    boundary.position.z = 20000.F - float(distance);
    assert(select(boundary));
    if (ordinary.size() != 64 || draws.empty()) {
      continue;
    }
    for (const auto &draw : draws) {
      assert(!draw.aggregate);
      assert(draw.dither > 0.F && draw.dither < 1.F);
      sawSmallFade = sawSmallFade || draw.dither <= 1.F / 16.F;
    }
  }
  assert(sawSmallFade);

  // A moving and rotating camera must always account for every visible
  // placement exactly once as it crosses all three foliage tiers.
  bool sawNear = false, sawVoxel = false, sawAggregate = false;
  for (int frame = 0; frame < 120; ++frame) {
    const float angle = float(frame) * 0.05236F;
    const float radius =
        900.0F + 7100.0F * (0.5F + 0.5F * std::sin(frame * 0.11F));
    const Vec3 target{10014.0F, 50.5F, 20006.0F};
    Vec3 position{target.x + std::sin(angle) * radius, 52.0F,
                  target.z + std::cos(angle) * radius};
    Vec3 forward{target.x - position.x, target.y - position.y,
                 target.z - position.z};
    const float length = std::sqrt(
        forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
    forward = {forward.x / length, forward.y / length, forward.z / length};
    begin();
    auto moving = far;
    moving.position = position;
    moving.forward = forward;
    assert(select(moving));
    assert(renderer.statistics().selectionPreparationsThisPresentation == 1);
    std::size_t accounted = ordinary.size();
    bool transitioning = false;
    for (const auto &draw : draws) {
      accounted += draw.sourceInstances;
      transitioning = transitioning || draw.dither > 0.0F;
      sawAggregate = sawAggregate || draw.aggregate;
      sawVoxel = sawVoxel || !draw.aggregate;
    }
    sawNear = sawNear || !ordinary.empty();
    assert(accounted > 0);
    assert(transitioning || accounted <= 64);
  }
  assert(sawNear && sawVoxel && sawAggregate);
  // Replacing live instance storage invalidates the complete replacement.
  world.entities.front().component<MeshInstances3DComponent>()->eraseTransform(
      "0");
  begin();
  assert(!select(far));
  world.entities.clear();
  begin();
  // Same IDs in a replacement registry must not reuse the previous world's
  // tiles.
  World replacement;
  Entity another;
  another.id = "canopy";
  another.setComponent(Transform3DComponent{});
  replacement.entities.push_back(std::move(another));
  preparation.reset();
  assert(renderer.beginPresentation(
      replacement, preparation.worldSources(replacement),
      [&](std::string_view) { return volume; }, error));
  assert(!renderer.select(replacement.entities.front(), {}, far, far, ordinary,
                          draws));
}
void shadowCascadesPreserveFoliageSelection() {
  BgfxGraphicsDevice graphics;
  std::string error;
  assert(graphics.initialize(
      {.api = GraphicsApi::Noop, .width = 64, .height = 64}, error));
  auto resources = createBgfxGpuResources();
  JobSystem jobs(1);
  FoliageVolumeRenderer3D renderer(*resources, jobs);
  auto volume = std::make_shared<const FoliageVoxelVolume3D>(solid());
  World world;
  Entity entity;
  entity.id = "shadow-canopy";
  entity.setComponent(Transform3DComponent{.position = {10000, 50, 20000}});
  entity.setComponent(TerrainScatterBatch{.hierarchical = true});
  entity.setComponent(MeshRendererComponent{.model = "asset://test/tree"});
  MeshInstances3DComponent instances;
  for (unsigned index = 0; index < 64; ++index) {
    instances.setTransform(
        std::to_string(index),
        {.position = {float(index % 8) * 4, 0, float(index / 8) * 4}});
  }
  entity.setComponent(std::move(instances));
  world.entities.push_back(std::move(entity));

  MeshInstancePreparation3D preparation;
  assert(renderer.beginPresentation(
      world, preparation.worldSources(world),
      [&](std::string_view) { return volume; }, error));
  static_cast<void>(graphics.endFrame());

  BgfxCameraFrame3D lodCamera;
  lodCamera.position = {10000, 50, 0};
  lodCamera.viewportWidth = 2560;
  lodCamera.viewportHeight = 1440;
  lodCamera.camera.farClip = 50000;
  std::vector<std::size_t> ordinary;
  std::vector<FoliageVolumeDraw3D> draws;
  const WorldTransform3D owner{{10000, 50, 20000}};
  const auto ready = [&] {
    draws.clear();
    return renderer.select(world.entities.front(), owner, lodCamera, lodCamera,
                           ordinary, draws);
  };
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!ready()) {
    assert(std::chrono::steady_clock::now() < deadline);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    preparation.reset();
    assert(renderer.beginPresentation(
        world, preparation.worldSources(world),
        [&](std::string_view) { return volume; }, error));
    static_cast<void>(graphics.endFrame());
  }

  std::array<BgfxCameraFrame3D, 4> cascades;
  for (std::size_t index = 0; index < cascades.size(); ++index) {
    auto &frame = cascades[index];
    frame.viewId = static_cast<std::uint16_t>(index);
    frame.position = {10000, 200, 20000};
    frame.forward = {0, -1, 0};
    frame.up = {0, 0, 1};
    frame.lodPosition = Vec3{10000, 50, 0};
    frame.viewportWidth = frame.viewportHeight = 512;
    frame.camera.perspective = false;
    frame.camera.orthographicSize = 40.F * (1.F + float(index));
    frame.camera.nearClip = .001F;
    frame.camera.farClip = 500.F;
    frame.pass = BgfxCameraPass3D::Shadow;
    frame.shadowModelLodDistanceFloor = 20.F * float(index);
  }
  const ModelBoundsResolver3D bounds = [](std::string_view) {
    return std::optional<MeshBounds3D>(MeshBounds3D{{-1, -1, -1}, {1, 1, 1}});
  };
  MeshInstancePreparation3D referencePreparation;
  std::array<PreparedInstanceView3D, 4> referenceViews;
  std::array<PreparedInstanceView3D, 4> cachedViews;
  ShadowCasterCache3D cache;
  prepareShadowCasters3D(cache, world, cascades.front(), preparation, nullptr,
                         nullptr, bounds);
  assert(cache.statistics().candidateSources == 1);
  std::size_t totalAggregateDraws = 0;
  for (std::size_t index = 0; index < cascades.size(); ++index) {
    const auto foliage = [&](const Entity &source,
                             const WorldTransform3D &sourceOwner,
                             std::vector<std::size_t> &copies,
                             std::vector<FoliageVolumeDraw3D> &selected) {
      return renderer.select(source, sourceOwner, cascades[index], lodCamera,
                             copies, selected);
    };
    const auto reference = extractVisibleMeshes3D(
        world, cascades[index], nullptr, nullptr, &lodCamera, nullptr, nullptr,
        nullptr, nullptr, bounds, &referencePreparation, &referenceViews[index],
        {}, {}, foliage);
    const auto cached = extractVisibleMeshes3D(
        world, cascades[index], nullptr, nullptr, &lodCamera, nullptr, nullptr,
        nullptr, nullptr, bounds, &preparation, &cachedViews[index], {}, {},
        foliage, &cache);
    assert(cached.scannedSources == cache.statistics().candidateSources);
    assert(cached.meshes.size() == reference.meshes.size());
    assert(cached.foliageVolumes.size() == reference.foliageVolumes.size());
    for (std::size_t draw = 0; draw < cached.meshes.size(); ++draw) {
      assert(cached.meshes[draw].entity == reference.meshes[draw].entity);
      assert(cached.meshes[draw].transform.position.x ==
             reference.meshes[draw].transform.position.x);
      assert(cached.meshes[draw].transform.position.z ==
             reference.meshes[draw].transform.position.z);
      assert(cached.meshes[draw].foliageDetailed ==
             reference.meshes[draw].foliageDetailed);
    }
    for (std::size_t draw = 0; draw < cached.foliageVolumes.size(); ++draw) {
      const auto &left = cached.foliageVolumes[draw];
      const auto &right = reference.foliageVolumes[draw];
      assert(left.brick == right.brick);
      assert(left.aggregate == right.aggregate);
      assert(left.sourceInstances == right.sourceInstances);
      assert(left.dither == right.dither);
      assert(left.transform.position.x == right.transform.position.x);
      assert(left.transform.position.z == right.transform.position.z);
      totalAggregateDraws += left.aggregate ? 1U : 0U;
    }
    assert(cache.statistics().extractedViews == index + 1);
    assert(renderer.statistics().selectionPreparationsThisPresentation == 1);
  }
  assert(totalAggregateDraws > 0);
}

} // namespace
int main() {
  surfaceAndOpacity();
  actualPlacementHierarchy();
  selectionAndLifetime();
  shadowCascadesPreserveFoliageSelection();
  std::cout
      << "PASS: real foliage voxelization, tile ownership and retirement\n";
}
