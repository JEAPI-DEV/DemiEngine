#include "demi/runtime/profiling/RuntimeProfiler.h"
#include "demi/runtime/render/BgfxRenderer3D.h"
#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/bgfx3d/GpuFarInstanceSources3D.h"
#include "demi/runtime/render/bgfx3d/GpuMesh3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include "demi/runtime/render/bgfx3d/SceneVisibility3D.h"
#include "demi/runtime/terrain/TerrainGraphExecutor.h"
#include "demi/runtime/terrain/TerrainWaterMesh.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <iostream>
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
        {.id = 0,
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
         .frameBuffer = target.frameBuffer,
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
             float maximumDistance, std::optional<Vec3> lodOverride = {}) {
  SceneFrustum3D frustum(frame);
  const auto lodPosition = lodOverride.value_or(frame.position);
  std::vector<std::array<float, 16>> reference;
  for (const auto &record : source) {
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
  lifetime(fixture);
  waterPreservesOpaquePassCounters(fixture);
  std::cout << "PASS: parallel GPU compaction matches CPU pixels and "
               "persistent source lifetime\n";
}
