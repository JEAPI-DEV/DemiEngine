#include "demi/runtime/profiling/RuntimeProfiler.h"
#include "demi/runtime/render/BgfxRenderer3D.h"
#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/bgfx3d/FoliageVolumeRenderer3D.h"
#include "demi/runtime/render/bgfx3d/GpuFarInstanceSources3D.h"
#include "demi/runtime/render/bgfx3d/GpuMesh3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include "demi/runtime/render/bgfx3d/ModelLodSampling3D.h"
#include "demi/runtime/render/bgfx3d/SceneVisibility3D.h"
#include "demi/runtime/terrain/TerrainGraphExecutor.h"
#include "demi/runtime/terrain/TerrainScatterBatches.h"
#include "demi/runtime/terrain/TerrainWaterMesh.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <thread>

using namespace demi::runtime;
using namespace demi::runtime::render;

namespace {
struct Fixture {
  BgfxGraphicsDevice device;
  std::unique_ptr<GpuResources> resources;
  std::unique_ptr<RenderCommands> commands;
  std::unique_ptr<GpuMesh3D> mesh;
  ProgramHandle program;
  TextureHandle white;
  SamplerHandle sampler;
  RenderTargetHandles target;
  TextureHandle staging;
  std::array<UniformHandle, 10> handles;
  std::array<std::array<float, 4>, 10> values{};
  std::array<DrawUniformValue, 10> uniforms;
  std::string error;
  Fixture() {
    assert(device.initialize({.api = GraphicsApi::Vulkan,
                              .width = 64,
                              .height = 64,
                              .vsync = false,
                              .offscreen = true},
                             error));
    resources = createBgfxGpuResources();
    commands = createBgfxRenderCommands(*resources, {}, &error);
    mesh = std::make_unique<GpuMesh3D>(*resources);
    const std::array<Vec3, 4> quad{
        {{-.4F, -.4F, 0}, {.4F, -.4F, 0}, {.4F, .4F, 0}, {-.4F, .4F, 0}}};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    assert(mesh->upload(quad, {}, indices, 0xffffffffU, error));
    program =
        resources->createBuiltinProgram(BuiltinProgram::Lit3DInstanced, error);
    const std::array<std::byte, 4> pixel{std::byte{255}, std::byte{255},
                                         std::byte{255}, std::byte{255}};
    white = resources->createTexture({.data = pixel}, error);
    sampler = resources->createSampler("s_texColor", error);
    target = resources->createRenderTarget({.width = 64, .height = 64}, error);
    staging = resources->createTexture(
        {.width = 64, .height = 64, .blitDestination = true, .readback = true},
        error);
    assert(program && white && sampler && target.frameBuffer && staging);
    const std::array<const char *, 10> names{
        "u_tint",           "u_alphaCutoff", "u_debugMode",
        "u_lightDirection", "u_lightColor",  "u_ambientColor",
        "u_viewPosition",   "u_metalRough",  "u_shadowConfig",
        "u_lightData"};
    values[0] = {0, 1, 0, 1};
    values[5] = {1, 1, 1, 1};
    values[7] = {0, .8F, 1, 0};
    for (std::size_t i = 0; i < names.size(); ++i) {
      handles[i] =
          resources->createUniform(names[i], UniformType::Vec4, 1, error);
      uniforms[i] = {.handle = handles[i], .values = values[i]};
    }
  }
  ~Fixture() {
    mesh.reset();
    for (auto handle : handles) {
      assert(resources->destroy(handle));
    }
    assert(resources->destroy(program));
    assert(resources->destroy(white));
    assert(resources->destroy(sampler));
    assert(resources->destroy(staging));
    assert(resources->destroy(target.frameBuffer));
    assert(resources->destroy(target.depth));
    assert(resources->destroy(target.color));
  }
  void configure(const BgfxCameraFrame3D &frame) {
    values[6] = {frame.position.x, frame.position.y, frame.position.z, 0};
    assert(commands->configureView3D(
        {.id = frame.viewId,
         .width = 64,
         .height = 64,
         .clearRgba = 0x0000ffffU,
         .eye = {frame.position.x, frame.position.y, frame.position.z},
         .forward = {frame.forward.x, frame.forward.y, frame.forward.z},
         .up = {frame.up.x, frame.up.y, frame.up.z},
         .verticalFovDegrees = frame.camera.fov,
         .nearClip = frame.camera.nearClip,
         .farClip = frame.camera.farClip,
         .orthographicSize = frame.camera.orthographicSize,
         .perspective = frame.camera.perspective,
         .frameBuffer =
             frame.frameBuffer ? frame.frameBuffer : target.frameBuffer,
         .sequential = true},
        error));
  }
  std::vector<std::byte> read() {
    assert(commands->copyTexture(1, target.color, staging, 64, 64, error));
    auto result = resources->readTexture(staging, error);
    assert(result);
    for (unsigned i = 0;
         i < 32 && result->status == TextureReadbackStatus::Pending; ++i) {
      static_cast<void>(device.endFrame());
    }
    assert(result->status == TextureReadbackStatus::Ready);
    return result->pixels;
  }
};
std::vector<GpuInstanceRecord3D> records(std::size_t count, Vec3 origin) {
  std::vector<GpuInstanceRecord3D> result;
  for (std::size_t i = 0; i < count; ++i) {
    const Vec3 position{origin.x + float(i % 64) - 31.5F,
                        origin.y + float(i / 64) - 31.5F, origin.z + 10};
    result.push_back(
        {composeMeshTransform3D({.position = position}, {1, 1, 1}),
         {position.x + .1F, position.y - .2F, position.z + .3F, .5F}});
  }
  return result;
}
void compare(Fixture &fixture, GpuInstanceCompaction3D &compaction,
             std::span<const GpuInstanceRecord3D> source,
             BgfxCameraFrame3D frame, float minimumDistance,
             float maximumDistance, std::optional<Vec3> lodOverride = {},
             std::span<const std::uint32_t> selection = {}) {
  SceneFrustum3D frustum(frame);
  const auto lodPosition = lodOverride.value_or(frame.position);
  std::vector<std::array<float, 16>> reference;
  for (std::size_t index = 0; index < source.size(); ++index) {
    if (!selection.empty() &&
        (selection[index / 32] & (std::uint32_t{1} << (index % 32))) == 0) {
      continue;
    }
    const auto &record = source[index];
    const float x = record.transform[12] - lodPosition.x;
    const float y = record.transform[13] - lodPosition.y;
    const float z = record.transform[14] - lodPosition.z;
    const auto distance = x * x + y * y + z * z;
    const bool withinRange =
        distance >= minimumDistance * minimumDistance &&
        (maximumDistance <= 0 || distance < maximumDistance * maximumDistance);
    if (withinRange &&
        (record.bounds[3] < 0 ||
         frustum.visibleSphere(
             {record.bounds[0], record.bounds[1], record.bounds[2]},
             record.bounds[3]))) {
      reference.push_back(record.transform);
    }
  }
  const DrawState state{.depthTest = DepthTest::Less,
                        .cull = CullMode::None,
                        .writeDepth = true,
                        .multisampling = false};
  fixture.configure(frame);
  if (!reference.empty()) {
    assert(fixture.mesh->drawInstanced(
        *fixture.commands, 0, fixture.program, fixture.white, fixture.sampler,
        reference, state, fixture.error, fixture.uniforms));
  }
  const auto expected = fixture.read();
  GpuInstanceStream3D stream(*fixture.resources);
  assert(stream.initialize(source, fixture.error));
  if (!selection.empty()) {
    assert(stream.setSelection(selection, fixture.error));
  }
  fixture.configure(frame);
  assert(compaction.dispatch(*fixture.commands, stream, frame, lodPosition,
                             minimumDistance, maximumDistance, 6, 0,
                             fixture.error));
  assert(fixture.mesh->drawGpuInstanced(
      *fixture.commands, 0, fixture.program, fixture.white, fixture.sampler,
      stream.instances(), stream.indirect(), state, fixture.error,
      fixture.uniforms));
  const auto actual = fixture.read();
  if (actual != expected) {
    std::size_t differences = 0;
    for (std::size_t i = 0; i < actual.size(); ++i) {
      differences += actual[i] != expected[i] ? 1U : 0U;
    }
    std::cerr << "GPU/CPU pixel mismatch: " << differences
              << " bytes, source=" << source.size()
              << ", reference=" << reference.size() << '\n';
    assert(false);
  }
}
void cascadesShareOneGpuStream(Fixture &fixture,
                               GpuInstanceCompaction3D &compaction,
                               bool changingTierMasks = false) {
  const auto source = records(4093, {});
  std::array<BgfxCameraFrame3D, 4> frames;
  std::array<std::vector<std::uint32_t>, 4> masks;
  for (std::size_t view = 0; view < masks.size(); ++view) {
    masks[view].assign(((source.size() + 127) / 128) * 4, 0);
    for (std::size_t index = view; index < source.size(); index += 4) {
      masks[view][index / 32] |= std::uint32_t{1} << (index % 32);
    }
  }
  std::array<std::vector<std::byte>, 4> expected;
  std::array<RenderTargetHandles, 4> targets;
  std::array<TextureHandle, 4> staging;
  std::array<std::shared_ptr<TextureReadback>, 4> images;
  const DrawState state{.depthTest = DepthTest::Less,
                        .cull = CullMode::None,
                        .writeDepth = true,
                        .multisampling = false};
  for (std::size_t cascade = 0; cascade < frames.size(); ++cascade) {
    auto &frame = frames[cascade];
    frame.viewportWidth = frame.viewportHeight = 64;
    frame.camera.perspective = false;
    frame.camera.orthographicSize = 24.F + float(cascade) * 12.F;
    frame.camera.farClip = 100;
    frame.pass = BgfxCameraPass3D::Shadow;
    frame.shadowCasterHull.count = 2;
    frame.shadowCasterHull.planes[0] = {1, 0, 0, 4.F + float(cascade) * 3.F};
    frame.shadowCasterHull.planes[1] = {0, 1, 0, 8.F + float(cascade) * 2.F};
    const auto minimum = float(cascade) * 9.F;
    SceneFrustum3D frustum(frame);
    std::vector<std::array<float, 16>> reference;
    for (std::size_t index = 0; index < source.size(); ++index) {
      if (changingTierMasks && (masks[cascade][index / 32] &
                                (std::uint32_t{1} << (index % 32))) == 0) {
        continue;
      }
      const auto &record = source[index];
      const Vec3 root{record.transform[12], record.transform[13],
                      record.transform[14]};
      const auto squared = root.x * root.x + root.y * root.y + root.z * root.z;
      if (squared >= minimum * minimum &&
          frustum.visibleSphere(
              {record.bounds[0], record.bounds[1], record.bounds[2]},
              record.bounds[3])) {
        reference.push_back(record.transform);
      }
    }
    fixture.configure(frame);
    if (!reference.empty()) {
      assert(fixture.mesh->drawInstanced(
          *fixture.commands, 0, fixture.program, fixture.white, fixture.sampler,
          reference, state, fixture.error, fixture.uniforms));
    }
    expected[cascade] = fixture.read();
    targets[cascade] = fixture.resources->createRenderTarget(
        {.width = 64, .height = 64}, fixture.error);
    staging[cascade] = fixture.resources->createTexture(
        {.width = 64, .height = 64, .blitDestination = true, .readback = true},
        fixture.error);
    assert(targets[cascade].frameBuffer && staging[cascade]);
  }
  GpuInstanceStream3D stream(*fixture.resources);
  assert(stream.initialize(source, fixture.error));
  // Queue all four compute/draw/copy views before advancing the frame. The
  // same counter, compacted records and indirect command are reused on-device.
  for (std::size_t cascade = 0; cascade < frames.size(); ++cascade) {
    auto frame = frames[cascade];
    frame.viewId = std::uint16_t(cascade * 2);
    frame.frameBuffer = targets[cascade].frameBuffer;
    fixture.configure(frame);
    if (changingTierMasks) {
      assert(stream.setSelection(masks[cascade], fixture.error));
      // Identical ownership retains its immutable buffer.
      assert(stream.setSelection(masks[cascade], fixture.error));
    }
    assert(compaction.dispatch(*fixture.commands, stream, frame, {},
                               float(cascade) * 9.F, 0, 6, 0, fixture.error));
    assert(fixture.mesh->drawGpuInstanced(
        *fixture.commands, frame.viewId, fixture.program, fixture.white,
        fixture.sampler, stream.instances(), stream.indirect(), state,
        fixture.error, fixture.uniforms));
    assert(
        fixture.commands->copyTexture(frame.viewId + 1, targets[cascade].color,
                                      staging[cascade], 64, 64, fixture.error));
    images[cascade] =
        fixture.resources->readTexture(staging[cascade], fixture.error);
    assert(images[cascade]);
  }
  for (unsigned attempt = 0; attempt < 32; ++attempt) {
    static_cast<void>(fixture.device.endFrame());
    if (std::all_of(images.begin(), images.end(), [](const auto &image) {
          return image->status == TextureReadbackStatus::Ready;
        })) {
      break;
    }
  }
  for (std::size_t cascade = 0; cascade < frames.size(); ++cascade) {
    assert(images[cascade]->status == TextureReadbackStatus::Ready);
    assert(images[cascade]->pixels == expected[cascade]);
    assert(fixture.resources->destroy(targets[cascade].frameBuffer));
    assert(fixture.resources->destroy(targets[cascade].depth));
    assert(fixture.resources->destroy(targets[cascade].color));
    assert(fixture.resources->destroy(staging[cascade]));
  }
}

void canopyVoxelParity(Fixture &fixture) {
  JobSystem jobs(1);
  const char *configured = std::getenv("DEMI_GPU_FOLIAGE_CULL");
  const std::optional<std::string> previous =
      configured ? std::optional<std::string>(configured) : std::nullopt;
  setenv("DEMI_GPU_FOLIAGE_CULL", "0", 1);
  FoliageVolumeRenderer3D cpu(*fixture.resources, jobs);
  setenv("DEMI_GPU_FOLIAGE_CULL", "1", 1);
  const char *shadowSetting = std::getenv("DEMI_GPU_SHADOW_CULL");
  const std::optional<std::string> previousShadow =
      shadowSetting ? std::optional<std::string>(shadowSetting) : std::nullopt;
  setenv("DEMI_GPU_SHADOW_CULL", "1", 1);
  FoliageVolumeRenderer3D gpu(*fixture.resources, jobs);
  setenv("DEMI_GPU_SHADOW_CULL", "0", 1);
  FoliageVolumeRenderer3D shadowFallback(*fixture.resources, jobs);
  if (previousShadow) {
    setenv("DEMI_GPU_SHADOW_CULL", previousShadow->c_str(), 1);
  } else {
    unsetenv("DEMI_GPU_SHADOW_CULL");
  }
  if (previous) {
    setenv("DEMI_GPU_FOLIAGE_CULL", previous->c_str(), 1);
  } else {
    unsetenv("DEMI_GPU_FOLIAGE_CULL");
  }
  auto volume = std::make_shared<FoliageVoxelVolume3D>();
  volume->bounds = {{0, 0, 0}, {2, 2, 2}};
  volume->cellSize = 1;
  volume->geometricError = .001F;
  volume->dimensions = {2, 2, 2};
  volume->cells = {0, 0, 0, 0, 0xff00ff00U, 0xff00ff00U, 0xff00ff00U, 0};
  World world;
  Entity entity;
  entity.id = "canopy-parity";
  entity.setComponent(Transform3DComponent{});
  entity.setComponent(TerrainScatterBatch{.hierarchical = true});
  entity.setComponent(MeshRendererComponent{.model = "asset://test/tree"});
  MeshInstances3DComponent copies;
  // Below the aggregate threshold; asymmetric bounds, rotation, scale and
  // copies outside the view exercise the real voxel-box record construction.
  for (unsigned index = 0; index < 7; ++index) {
    copies.setTransform(std::to_string(index),
                        {.position = {float(index) * 6 - 12, -1, 10},
                         .rotation = {0, float(index) * 11, 0},
                         .scale = {1, 1 + float(index) * .1F, 1}});
  }
  entity.setComponent(std::move(copies));
  world.entities.push_back(std::move(entity));
  BgfxCameraFrame3D main;
  main.viewportWidth = main.viewportHeight = 64;
  main.camera.perspective = false;
  main.camera.orthographicSize = 32;
  main.camera.farClip = 100;
  const auto capture = [&](FoliageVolumeRenderer3D &renderer,
                           const BgfxCameraFrame3D &frame,
                           WorldTransform3D owner, bool accelerated) {
    MeshInstancePreparation3D preparation;
    std::vector<std::size_t> ordinary;
    std::vector<FoliageVolumeDraw3D> draws;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (;;) {
      preparation.reset();
      assert(renderer.beginPresentation(
          world, preparation.worldSources(world),
          [&](std::string_view) { return volume; }, fixture.error));
      if (renderer.select(world.entities.front(), owner, frame, main, ordinary,
                          draws)) {
        break;
      }
      assert(std::chrono::steady_clock::now() < deadline);
      static_cast<void>(fixture.device.endFrame());
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(ordinary.empty());
    if (accelerated) {
      assert(draws.size() == 1 && draws.front().gpuInstances);
    } else {
      assert(std::none_of(draws.begin(), draws.end(), [](const auto &draw) {
        return draw.gpuInstances != nullptr;
      }));
    }
    fixture.configure(frame);
    std::uint32_t drawCount = 0;
    std::uint32_t triangles = 0;
    assert(renderer.submit(draws, *fixture.commands, frame, fixture.sampler,
                           fixture.uniforms, drawCount, triangles,
                           fixture.error));
    return fixture.read();
  };
  const auto compareCanopy = [&](const BgfxCameraFrame3D &frame,
                                 WorldTransform3D owner) {
    const auto expected = capture(cpu, frame, owner, false);
    const auto actual = capture(gpu, frame, owner, true);
    assert(actual == expected);
    // Reject a vacuous parity result from accidentally drawing no foliage.
    std::size_t green = 0;
    for (std::size_t pixel = 0; pixel < actual.size(); pixel += 4) {
      green += std::to_integer<unsigned>(actual[pixel + 1]) > 32;
    }
    assert(green > 0);
  };
  compareCanopy(main, {});
  auto perspective = main;
  perspective.camera.perspective = true;
  compareCanopy(perspective, {});
  auto translated = main;
  translated.position = {10000, 500, 20000};
  compareCanopy(translated, {.position = translated.position});
  auto shadow = main;
  shadow.pass = BgfxCameraPass3D::Shadow;
  shadow.shadowCasterHull.count = 1;
  shadow.shadowCasterHull.planes[0] = {1, 0, 0, 4};
  compareCanopy(shadow, {});
  assert(capture(cpu, shadow, {}, false) ==
         capture(shadowFallback, shadow, {}, false));
  assert(capture(cpu, main, {}, false) ==
         capture(shadowFallback, main, {}, true));
  assert(shadowFallback.statistics().gpuShadowDispatches == 0);
  // Retained source records must be rebuilt when owner or mesh dimensions
  // change, even though neither changes the authored instance revision.
  compareCanopy(main, {.position = {2, 1, 0}, .rotation = {0, 7, 0}});
  world.entities.front().component<MeshRendererComponent>()->size = {2, 1, 1};
  compareCanopy(main, {});
  world.entities.front().component<MeshRendererComponent>()->cullDistance = 16;
  compareCanopy(main, {});
  world.entities.front().component<MeshInstances3DComponent>()->eraseTransform(
      "0");
  compareCanopy(main, {});
  auto outsideCell = main;
  outsideCell.position.x = 1000;
  std::vector<std::size_t> ordinary;
  std::vector<FoliageVolumeDraw3D> draws;
  assert(gpu.select(world.entities.front(), {}, outsideCell, main, ordinary,
                    draws));
  assert(ordinary.empty() && draws.empty());
  world.entities.clear();
  MeshInstancePreparation3D emptyPreparation;
  assert(gpu.beginPresentation(
      world, emptyPreparation.worldSources(world),
      [&](std::string_view) { return volume; }, fixture.error));
  assert(gpu.statistics().gpuBytes == 0);
}

void independentCompactionsPrecedeGraphics(
    Fixture &fixture, GpuInstanceCompaction3D &compaction) {
  const auto lower = records(1025, {0, 0, 0});
  const auto upper = records(1027, {0, 32, 0});
  std::vector<std::uint32_t> selection(((upper.size() + 127) / 128) * 4, 0);
  std::vector<std::array<float, 16>> lowerMatrices;
  std::vector<std::array<float, 16>> upperMatrices;
  for (const auto &record : lower) {
    lowerMatrices.push_back(record.transform);
  }
  for (std::size_t index = 0; index < upper.size(); index += 3) {
    selection[index / 32] |= std::uint32_t{1} << (index % 32);
    upperMatrices.push_back(upper[index].transform);
  }
  const std::array<float, 4> red{1, 0, 0, 1};
  auto redUniforms = fixture.uniforms;
  redUniforms[0].values = red;
  BgfxCameraFrame3D frame;
  frame.viewportWidth = frame.viewportHeight = 64;
  frame.camera.perspective = false;
  frame.camera.orthographicSize = 64;
  frame.camera.farClip = 100;
  const DrawState state{.depthTest = DepthTest::Less,
                        .cull = CullMode::None,
                        .writeDepth = true,
                        .multisampling = false};
  fixture.configure(frame);
  assert(fixture.mesh->drawInstanced(
      *fixture.commands, 0, fixture.program, fixture.white, fixture.sampler,
      lowerMatrices, state, fixture.error, fixture.uniforms));
  assert(fixture.mesh->drawInstanced(
      *fixture.commands, 0, fixture.program, fixture.white, fixture.sampler,
      upperMatrices, state, fixture.error, redUniforms));
  const auto expected = fixture.read();
  GpuInstanceStream3D first(*fixture.resources);
  GpuInstanceStream3D second(*fixture.resources);
  assert(first.initialize(lower, fixture.error));
  assert(second.initialize(upper, fixture.error));
  assert(second.setSelection(selection, fixture.error));
  fixture.configure(frame);
  assert(compaction.dispatch(*fixture.commands, first, frame, {}, 0, 0, 6, 0,
                             fixture.error));
  assert(compaction.dispatch(*fixture.commands, second, frame, {}, 0, 0, 6, 0,
                             fixture.error));
  assert(fixture.mesh->drawGpuInstanced(
      *fixture.commands, 0, fixture.program, fixture.white, fixture.sampler,
      first.instances(), first.indirect(), state, fixture.error,
      fixture.uniforms));
  assert(fixture.mesh->drawGpuInstanced(*fixture.commands, 0, fixture.program,
                                        fixture.white, fixture.sampler,
                                        second.instances(), second.indirect(),
                                        state, fixture.error, redUniforms));
  assert(fixture.read() == expected);
}

void lifetime(Fixture &fixture) {
  JobSystem jobs(1);
  GpuFarInstanceSources3D cache(*fixture.resources, jobs);
  assert(cache.enabled());
  MeshInstances3DComponent instances;
  for (unsigned i = 0; i < 1025; ++i) {
    instances.setTransform(std::to_string(i), {.position = {float(i), 0, 100}});
  }
  GpuFarInstanceSource3D source{.id = "stable-source",
                                .instances = &instances,
                                .owner = {},
                                .meshSize = {1, 1, 1},
                                .bounds = {{-.5F, -.5F, -.5F}, {.5F, .5F, .5F}},
                                .farBegin = 50};
  auto settle = [&] {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);
    do {
      assert(cache.prepare(123, std::span(&source, 1), fixture.error));
      assert(std::chrono::steady_clock::now() < deadline);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (!cache.farBegin(source.id));
  };
  settle();
  auto *original = cache.stream(source.id);
  assert(original && original->count() == 1025);
  source.farBegin = 80;
  assert(cache.prepare(123, std::span(&source, 1), fixture.error));
  assert(cache.stream(source.id) == original);
  assert(cache.statistics().uploadedRecords == 0);
  assert(cache.farBegin(source.id) == 80);
  instances.eraseTransform("0");
  settle();
  assert(cache.stream(source.id)->count() == 1024);
  source.owner.position = {10000, 500, 20000};
  source.meshSize = {2, 1, 3};
  settle();
  assert(cache.stream(source.id)->count() == 1024);
  assert(cache.prepare(123, {}, fixture.error));
  assert(!cache.farBegin(source.id));
  assert(cache.statistics().allocatedBytes == 0);
  assert(cache.prepare(456, {}, fixture.error));
  assert(!cache.stream(source.id));
}
void waterPreservesOpaquePassCounters(Fixture &fixture) {
  BgfxRenderer3D renderer(*fixture.resources, *fixture.commands);
  assert(renderer.initialize(fixture.error));
  World world;
  Entity batch;
  batch.id = "opaque-instances";
  batch.setComponent(Transform3DComponent{});
  batch.setComponent(
      MeshRendererComponent{.castsShadows = false, .shape = "cube"});
  MeshInstances3DComponent instances;
  instances.setTransform("first", {.position = {0, 0, 10}});
  instances.setTransform("second", {.position = {2, 0, 12}});
  batch.setComponent(std::move(instances));
  world.entities.push_back(std::move(batch));

  auto field = std::make_shared<HeightField>();
  auto artifacts = std::make_shared<TerrainGraphArtifacts>();
  TerrainWaterBodySpec body;
  body.id = "lake";
  body.kind = TerrainWaterBody::Lake;
  artifacts->water.bodies.push_back(body);
  TerrainWaterSurface surface;
  surface.id = body.id;
  surface.kind = body.kind;
  surface.vertices = {{-2, 0, 4}, {2, 0, 4}, {2, 0, 8}};
  surface.normals = {{0, 1, 0}, {0, 1, 0}, {0, 1, 0}};
  surface.depth = {1, 1, 1};
  surface.indices = {0, 1, 2};
  artifacts->waterResult.emplace();
  artifacts->waterResult->surfaces.push_back(surface);
  field->graphArtifacts = artifacts;
  Entity water;
  water.id = "water";
  water.setComponent(Transform3DComponent{});
  water.setComponent(MeshRendererComponent{.surfaceMode = "transparent",
                                           .vertices = surface.vertices,
                                           .normals = surface.normals});
  auto *waterMesh = water.component<MeshRendererComponent>();
  waterMesh->hasBounds = true;
  waterMesh->boundsMin = {-2, 0, 4};
  waterMesh->boundsMax = {2, 0, 8};
  water.setComponent(terrain_detail::TerrainGeneratedWaterSurface{
      .owner = "terrain",
      .bodyId = body.id,
      .appearance = body.appearance,
      .sourceField = field});
  world.entities.push_back(std::move(water));
  BgfxCameraFrame3D frame;
  frame.position = {0, 2, 0};
  frame.frameBuffer = fixture.target.frameBuffer;
  frame.viewportWidth = frame.viewportHeight = 64;
  RuntimeProfiler::setEnabled(true);
  RuntimeProfiler::beginFrame();
  assert(renderer.renderFrame(world, frame, .016F, fixture.error));
  const auto entries = RuntimeProfiler::frameEntries();
  const auto gauge = [&](std::string_view name) {
    const auto found =
        std::find_if(entries.begin(), entries.end(),
                     [&](const auto &entry) { return entry.name == name; });
    assert(found != entries.end() && found->hasGauge);
    return found->gauge;
  };
  assert(gauge("Renderer3D.water_capture_path") >= 0);
  assert(gauge("Renderer3D.opaque_plan_copies") == 2);
  RuntimeProfiler::setEnabled(false);
  static_cast<void>(fixture.device.endFrame());
}

} // namespace
int main() {
  Fixture fixture;
  canopyVoxelParity(fixture);
  GpuInstanceCompaction3D compaction(*fixture.resources);
  assert(compaction.supported());
  BgfxCameraFrame3D frame;
  frame.viewportWidth = frame.viewportHeight = 64;
  frame.camera.orthographicSize = 64;
  frame.camera.perspective = false;
  frame.camera.farClip = 100;
  auto source = records(4093, {});
  compare(fixture, compaction, source, frame, 0, 0);
  compare(fixture, compaction, source, frame, 15.123F, 35.789F);
  compare(fixture, compaction, source, frame, 0, 5);
  frame.camera.perspective = true;
  frame.camera.fov = 75;
  compare(fixture, compaction, source, frame, 0, 0);
  std::mt19937 random(0x574F524CU);
  std::uniform_real_distribution<float> offset(-4.F, 4.F);
  for (unsigned index = 0; index < 12; ++index) {
    frame.position = {offset(random), offset(random), offset(random)};
    const auto angle = offset(random) * .1F;
    frame.forward = {std::sin(angle), offset(random) * .05F, std::cos(angle)};
    frame.camera.perspective = (index & 1U) != 0;
    frame.camera.orthographicSize = 12.F + float(index) * 4;
    compare(fixture, compaction, source, frame, 0, 0);
  }
  frame.forward = {0, 0, 1};
  frame.position = {};
  frame.camera.perspective = true;
  compare(fixture, compaction, source, frame, 15.123F, 35.789F, Vec3{5, 0, 0});
  frame.position = {10000, 500, 20000};
  source = records(4093, frame.position);
  compare(fixture, compaction, source, frame, 15.123F, 35.789F);
  // Only a record in the final partial workgroup can produce visible pixels.
  source = records(129, {});
  for (auto &record : source) {
    record.bounds = {1000, 0, 10, 1};
  }
  source.back() = {composeMeshTransform3D({.position = {0, 0, 10}}, {1, 1, 1}),
                   {0, 0, 10, 1}};
  frame.position = {};
  compare(fixture, compaction, source, frame, 0, 0);
  std::vector<std::uint32_t> selection(((source.size() + 127) / 128) * 4, 0);
  compare(fixture, compaction, source, frame, 0, 0, {}, selection);
  selection[128 / 32] = 1;
  compare(fixture, compaction, source, frame, 0, 0, {}, selection);
  selection[128 / 32] = 0;
  selection[0] = 1;
  compare(fixture, compaction, source, frame, 0, 0, {}, selection);

  // Camera-relative outward hulls tighten each cascade independently. The
  // raster reference uses the same receiver-hull contract as source extraction.
  frame.camera.perspective = false;
  frame.camera.orthographicSize = 64;
  source = records(4093, {});
  frame.pass = BgfxCameraPass3D::Shadow;
  frame.shadowCasterHull.origin = {0, 0, 0};
  frame.shadowCasterHull.planes[0] = {1, 0, 0, 8};
  frame.shadowCasterHull.planes[1] = {-1, 0, 0, 12};
  frame.shadowCasterHull.planes[2] = {0, 1, 0, 6};
  frame.shadowCasterHull.planes[3] = {0, -1, 0, 10};
  frame.shadowCasterHull.count = 4;
  compare(fixture, compaction, source, frame, 0, 0);
  frame.shadowCasterHull.planes[0][3] = -100;
  compare(fixture, compaction, source, frame, 0, 0);
  frame.shadowCasterHull.planes[0][3] = 8;
  frame.position = {10000, 500, 20000};
  frame.shadowCasterHull.origin = {10000, 500, 20000};
  source = records(4093, frame.position);
  compare(fixture, compaction, source, frame, 0, 0);
  const auto mainPosition = frame.position;
  frame.position.z -= 20;
  compare(fixture, compaction, source, frame, 15.123F, 35.789F, mainPosition);
  // Later views must not retain hull planes from a preceding cascade.
  frame.shadowCasterHull.count = 0;
  compare(fixture, compaction, source, frame, 0, 0);

  MeshRendererComponent policy;
  policy.mediumLodModel = "medium";
  policy.lowLodModel = "low";
  policy.mediumLodDistance = 30;
  policy.lowLodDistance = 100;
  for (const float floor :
       {0.F, 50.F, 100.F, 120.F, std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN()}) {
    const auto boundary = settledLowModelDistance3D(policy, true, floor);
    for (const float distance : {0.F, 30.F, 99.F, 100.F, 103.F, 120.F, 700.F}) {
      const auto selected =
          selectModelLodGeometry3D(policy, {0, 0, distance}, {}, false, floor);
      assert((distance >= boundary) == (selected.level == 2));
    }
  }
  assert(settledLowModelDistance3D(policy, false) == 115.F);
  independentCompactionsPrecedeGraphics(fixture, compaction);
  cascadesShareOneGpuStream(fixture, compaction);
  cascadesShareOneGpuStream(fixture, compaction, true);
  lifetime(fixture);
  waterPreservesOpaquePassCounters(fixture);
  std::cout << "PASS: parallel GPU compaction matches CPU pixels and "
               "persistent source lifetime\n";
}
