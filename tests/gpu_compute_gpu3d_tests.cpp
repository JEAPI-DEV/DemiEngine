#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/bgfx3d/FoliageBrickAtlas3D.h"
#include "demi/runtime/render/bgfx3d/FoliageBrickBindings3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.h"
#include "demi/runtime/render/bgfx3d/GpuMesh3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include "demi/runtime/render/bgfx3d/PrimitiveMeshFactory3D.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>

using namespace demi::runtime;
using namespace demi::runtime::render;

namespace {

struct SourceRecord {
  std::array<float, 16> transform;
  std::array<float, 4> bounds;
};
static_assert(sizeof(SourceRecord) == 80);

const std::array<float, 24> cullPlanesKeepingNear{
    -1.0F, 0.0F, 0.0F, 100.0F, // keeps x = 0, culls x = 1000
    0.0F,  0.0F, 0.0F, 0.0F,   0.0F, 0.0F, 0.0F, 0.0F,
    0.0F,  0.0F, 0.0F, 0.0F,   0.0F, 0.0F, 0.0F, 0.0F,
    0.0F,  0.0F, 0.0F, 0.0F};

const std::array<float, 24> cullPlanesCullingNear{
    1.0F, 0.0F, 0.0F, -100.0F, // culls x = 0, keeps x = 1000
    0.0F, 0.0F, 0.0F, 0.0F,    0.0F, 0.0F, 0.0F, 0.0F,
    0.0F, 0.0F, 0.0F, 0.0F,    0.0F, 0.0F, 0.0F, 0.0F,
    0.0F, 0.0F, 0.0F, 0.0F};

SourceRecord nearRecord(float radius) {
  return {.transform =
              composeMeshTransform3D({{0, 0, 11}, {}, {2, 2, 2}}, {1, 1, 1}),
          .bounds = {0, 0, 11, radius}};
}

SourceRecord farRecord(float radius) {
  return {.transform = composeMeshTransform3D(
                            {{1000, 0, 11}, {}, {2, 2, 2}}, {1, 1, 1}),
          .bounds = {1000, 0, 11, radius}};
}

} // namespace

int main() {
  std::string error;
  BgfxGraphicsDevice device;
  assert(device.initialize({.api = GraphicsApi::Vulkan,
                            .width = 64,
                            .height = 64,
                            .vsync = false,
                            .offscreen = true},
                           error));
  auto resources = createBgfxGpuResources();
  auto commands = createBgfxRenderCommands(*resources, {}, &error);
  assert(commands);
  const auto limits = resources->limits();
  assert(limits.supportsCompute);
  assert(limits.maxComputeBindings > 0);

  const auto instancedProgram = resources->createBuiltinProgram(
      BuiltinProgram::FoliageVoxel3DInstanced, error);
  const auto cullProgram =
      resources->createBuiltinComputeProgram(BuiltinComputeProgram::InstanceCull,
                                              error);
  const auto clearProgram = resources->createBuiltinComputeProgram(
      BuiltinComputeProgram::InstanceClear, error);
  const auto indirectProgram = resources->createBuiltinComputeProgram(
      BuiltinComputeProgram::InstanceIndirect, error);
  const auto sampler = resources->createSampler("s_texColor", error);
  const auto gridUniform =
      resources->createUniform("u_foliageGrid", UniformType::Vec4, 1, error);
  const auto rayUniform =
      resources->createUniform("u_foliageRay", UniformType::Vec4, 1, error);
  const auto atlasUniform =
      resources->createUniform("u_foliageAtlas", UniformType::Vec4, 1, error);
  const auto cullParamsUniform =
      resources->createUniform("u_cullParams", UniformType::Vec4, 1, error);
  const auto cullPlanesUniform =
      resources->createUniform("u_cullPlanes", UniformType::Vec4, 6, error);
  const auto drawParamsUniform =
      resources->createUniform("u_drawParams", UniformType::Vec4, 1, error);
  assert(instancedProgram && cullProgram && clearProgram && indirectProgram &&
         sampler && gridUniform && rayUniform && atlasUniform &&
         cullParamsUniform && cullPlanesUniform && drawParamsUniform);

  // Compute-write buffers are GPU-authored only.
  const std::array<std::byte, 64> initialBytes{};
  assert(!resources->createGpuBuffer(
      {.data = initialBytes,
       .byteSize = 64,
       .elementStride = 64,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite},
      error));
  assert(error.find("Compute-write") != std::string::npos);

  const auto invalidReadBuffer = resources->createGpuBuffer(
      {.byteSize = 64,
       .elementStride = 64,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite},
      error);
  const auto invalidWriteBuffer = resources->createGpuBuffer(
      {.data = initialBytes,
       .byteSize = 64,
       .elementStride = 64,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead},
      error);
  assert(invalidReadBuffer && invalidWriteBuffer);
  assert(!resources->updateGpuBuffer(invalidReadBuffer, initialBytes, error));
  assert(error.find("Compute-write") != std::string::npos);

  {
    // Dispatch validation: program kind, groups, view, access, stages.
    const std::array<float, 4> noParams{0, 0, 0, 0};
    ComputeDispatch dispatch{
        .viewId = 0,
        .program = cullProgram,
        .groupCountX = 1,
        .groupCountY = 1,
        .groupCountZ = 1,
    };
    auto invalid = dispatch;
    invalid.program = instancedProgram;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("compute program") != std::string::npos);

    invalid = dispatch;
    invalid.groupCountX = 0;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("nonzero") != std::string::npos);

    if (limits.maxViews <= UINT16_MAX) {
      invalid = dispatch;
      invalid.viewId = static_cast<std::uint16_t>(limits.maxViews);
      assert(!commands->dispatch(invalid, error));
      assert(error.find("view id") != std::string::npos);
    }

    const std::array<ComputeBufferBinding, 1> readOnWrite{{
        {.stage = 0,
         .buffer = invalidReadBuffer,
         .access = ComputeAccess::Read},
    }};
    invalid = dispatch;
    invalid.buffers = readOnWrite;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("incompatible") != std::string::npos);

    const std::array<ComputeBufferBinding, 1> writeOnRead{{
        {.stage = 0,
         .buffer = invalidWriteBuffer,
         .access = ComputeAccess::Write},
    }};
    invalid = dispatch;
    invalid.buffers = writeOnRead;
    assert(!commands->dispatch(invalid, error));

    const std::array<ComputeBufferBinding, 2> duplicateStages{{
        {.stage = 0,
         .buffer = invalidWriteBuffer,
         .access = ComputeAccess::Read},
        {.stage = 0,
         .buffer = invalidReadBuffer,
         .access = ComputeAccess::Write},
    }};
    invalid = dispatch;
    invalid.buffers = duplicateStages;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("same stage") != std::string::npos);

    const std::array<DrawUniformValue, 1> invalidUniform{{
        {.handle = UniformHandle{}, .values = noParams},
    }};
    invalid = dispatch;
    invalid.uniforms = invalidUniform;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("invalid uniform") != std::string::npos);
  }
  assert(resources->destroyGpuBuffer(invalidReadBuffer));
  assert(resources->destroyGpuBuffer(invalidWriteBuffer));

  FoliageVoxelVolume3D volume;
  volume.bounds = {{0, 0, 0}, {2, 2, 2}};
  volume.cellSize = 1;
  volume.dimensions = {2, 2, 2};
  volume.cells = {0, 0, 0, 0, 0xff00ff00U, 0xff00ff00U, 0xff00ff00U, 0};
  FoliageBrickAtlas3D atlas(*resources);
  FoliageVoxelBrick3D brick(atlas);
  assert(brick.upload(volume, error));

  PrimitiveMeshData3D cube;
  assert(createPrimitiveMesh3D("cube", cube));
  GpuMesh3D bounds(*resources);
  assert(bounds.upload(cube.positions, cube.textureCoordinates, cube.indices,
                        0xffffffffU, error));

  const auto target =
      resources->createRenderTarget({.width = 64, .height = 64}, error);
  const auto staging = resources->createTexture(
      {.width = 64, .height = 64, .blitDestination = true, .readback = true},
      error);
  assert(target.frameBuffer && target.color && staging);

  const std::array<const char *, 10> names{
      "u_tint",         "u_alphaCutoff",  "u_debugMode",    "u_lightDirection",
      "u_lightColor",   "u_ambientColor", "u_viewPosition", "u_metalRough",
      "u_shadowConfig", "u_lightData"};
  std::array<UniformHandle, 10> handles;
  std::array<std::array<float, 4>, 10> values{};
  values[0] = {1, 1, 1, 1};
  values[5] = {1, 1, 1, 1};
  values[2] = {0, 0, 0, 1};
  values[6] = {0, 0, 0, .01F};
  values[7] = {0, .8F, 1, 0}; // Unlit isolates the voxel color.
  std::array<DrawUniformValue, 10> uniforms;
  for (std::size_t i = 0; i < names.size(); ++i) {
    handles[i] =
        resources->createUniform(names[i], UniformType::Vec4, 1, error);
    assert(handles[i]);
    uniforms[i] = {.handle = handles[i], .values = values[i]};
  }
  BgfxCameraFrame3D frame;
  frame.viewportWidth = frame.viewportHeight = 64;
  frame.camera.perspective = false;
  frame.camera.orthographicSize = 4;
  const DrawState state{
      .depthTest = DepthTest::Less, .cull = CullMode::None, .writeDepth = true};

  const std::array<float, 4> cullParams{
      2.0F, // source count
      0.0F, // minimum squared root distance
      0.0F, // maximum squared root distance
      0.0F, // distance filter disabled
  };
  const std::array<SourceRecord, 2> initialSource{
      nearRecord(-1.0F), farRecord(2.0F)};
  const auto source = resources->createGpuBuffer(
      {.data = std::as_bytes(std::span(initialSource)),
       .byteSize = 160,
       .elementStride = 80,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead |
                GpuBufferUsage::cpuUpdate,
       .debugName = "compute test source records"},
      error);
  const auto visible = resources->createGpuBuffer(
      {.byteSize = 3 * 64,
       .elementStride = 64,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite,
       .debugName = "compute test visible records"},
      error);
  const auto counter = resources->createGpuBuffer(
      {.byteSize = 16,
       .elementStride = 16,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead |
                GpuBufferUsage::computeWrite,
       .debugName = "compute test counter"},
      error);
  const auto indirectCommands = resources->createGpuBuffer(
      {.byteSize = 32,
       .elementStride = 16,
       .usage = GpuBufferUsage::indirect | GpuBufferUsage::computeWrite,
       .debugName = "compute test indirect"},
      error);
  assert(source && visible && counter && indirectCommands);

  const std::uint32_t oneDraw = 1;
  const auto drawCount = resources->createGpuBuffer(
      {.data = std::as_bytes(std::span(&oneDraw, 1)),
       .byteSize = 4,
       .elementStride = 4,
       .usage = GpuBufferUsage::index32 | GpuBufferUsage::indirect |
                GpuBufferUsage::computeRead,
       .debugName = "compute test draw count"},
      error);
  assert(drawCount);

  const auto configureTargetView = [&]() {
    assert(commands->configureView3D(
        {.id = 0,
         .width = 64,
         .height = 64,
         .clearRgba = 0x0000ffffU,
         .farClip = 100,
         .orthographicSize = 4,
         .perspective = false,
         .frameBuffer = target.frameBuffer,
         .sequential = true},
        error));
  };

  const auto readback = [&](const bool indirect,
                             const bool indirectCount) {
    FoliageBrickBindings3D bindings(*commands, gridUniform, rayUniform,
                                    atlasUniform, frame);
    bindings.bind(brick);
    const GpuInstanceView instances{
        .buffer = visible, .first = 0, .count = 1, .stride = 64};
    IndirectDrawView indirectView;
    if (indirect) {
      indirectView.commands = indirectCommands;
      indirectView.first = 0;
      indirectView.count = 1;
      if (indirectCount) {
        indirectView.countBuffer = drawCount;
        indirectView.countIndex = 0;
        indirectView.maxCount = 1;
      }
    }
    assert(bounds.drawGpuInstanced(
        bindings, 0, instancedProgram, brick.texture, sampler, instances,
        indirectView, state, error, uniforms));
    assert(commands->copyTexture(1, target.color, staging, 64, 64, error));
    auto image = resources->readTexture(staging, error);
    assert(image);
    for (unsigned i = 0;
         i < 32 && image->status == TextureReadbackStatus::Pending; ++i) {
      static_cast<void>(device.endFrame());
    }
    assert(image->status == TextureReadbackStatus::Ready);
    unsigned greenPixels = 0;
    for (unsigned y = 0; y < image->height; ++y) {
      for (unsigned x = 0; x < image->width; ++x) {
        const auto offset = (y * image->width + x) * 4;
        const auto red = std::to_integer<unsigned>(image->pixels[offset]);
        const auto green = std::to_integer<unsigned>(image->pixels[offset + 1]);
        const auto blue = std::to_integer<unsigned>(image->pixels[offset + 2]);
        if (red < 3 && green > 252 && blue < 3) {
          ++greenPixels;
        }
      }
    }
    return greenPixels;
  };

  const auto dispatchCull = [&](const std::array<float, 24> &planes) {
    configureTargetView();
    const std::array<DrawUniformValue, 2> dispatchUniforms{{
        {.handle = cullParamsUniform, .values = cullParams},
        {.handle = cullPlanesUniform, .values = planes, .count = 6},
    }};
    const std::array<ComputeBufferBinding, 4> bindings{{
        {.stage = 0, .buffer = source, .access = ComputeAccess::Read},
        {.stage = 1,
         .buffer = indirectCommands,
         .access = ComputeAccess::Write},
        {.stage = 2, .buffer = visible, .access = ComputeAccess::Write},
        {.stage = 3, .buffer = counter, .access = ComputeAccess::ReadWrite},
    }};
    ComputeDispatch clear{
        .viewId = 0,
        .program = clearProgram,
        .groupCountX = 1,
        .groupCountY = 1,
        .groupCountZ = 1,
    };
    const std::array<ComputeBufferBinding, 1> clearBindings{{
        {.stage = 0, .buffer = counter, .access = ComputeAccess::Write},
    }};
    clear.buffers = clearBindings;
    assert(commands->dispatch(clear, error));

    ComputeDispatch cull{
        .viewId = 0,
        .program = cullProgram,
        .groupCountX = 1,
        .groupCountY = 1,
        .groupCountZ = 1,
        .uniforms = dispatchUniforms,
        .buffers = bindings,
    };
    assert(commands->dispatch(cull, error));
    const std::array<float, 4> geometry{6, 0, 0, 0};
    const std::array<DrawUniformValue, 1> geometryUniforms{{
        {.handle = drawParamsUniform, .values = geometry}}};
    const std::array<ComputeBufferBinding, 2> finalizeBindings{{
        {.stage = 0, .buffer = counter, .access = ComputeAccess::Read},
        {.stage = 1, .buffer = indirectCommands, .access = ComputeAccess::Write}}};
    assert(commands->dispatch({.viewId = 0, .program = indirectProgram,
        .uniforms = geometryUniforms, .buffers = finalizeBindings}, error));
  };

  // Phase 1: the near record has a negative radius so bounds tests are
  // skipped, while the far record is culled by the plane. The compute shader
  // writes the near instance matrix and the draw consumes it.
  dispatchCull(cullPlanesKeepingNear);
  assert(readback(false, false) > 0);

  // Phase 2: changing only the near record radius to positive lets the plane
  // cull it. The visible record is no longer written, so nothing is drawn.
  const std::array<SourceRecord, 2> culledSource{
      nearRecord(2.0F), farRecord(2.0F)};
  assert(resources->updateGpuBuffer(source,
                                     std::as_bytes(std::span(culledSource)),
                                     error));
  dispatchCull(cullPlanesCullingNear);
  assert(readback(false, false) == 0);

  // Phase 3: the same compute-written visible record and indirect command are
  // consumed through indirect and indirect-count draw submission.
  const std::array<SourceRecord, 2> visibleSource{
      nearRecord(-1.0F), farRecord(2.0F)};
  assert(resources->updateGpuBuffer(source,
                                     std::as_bytes(std::span(visibleSource)),
                                     error));
  dispatchCull(cullPlanesKeepingNear);
  if (limits.supportsDrawIndirect) {
    assert(readback(true, false) > 0);
    if (limits.supportsDrawIndirectCount) {
      assert(readback(true, true) > 0);
    }
  }

  // The dedicated indirect-command compute program can turn a device count into
  // an indirect draw command when both capabilities are available.
  if (limits.supportsDrawIndirect) {
    const std::uint32_t oneInstance = 1;
    const auto instanceCount = resources->createGpuBuffer(
        {.data = std::as_bytes(std::span(&oneInstance, 1)),
         .byteSize = 4,
         .elementStride = 4,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead,
         .debugName = "compute test instance count"},
        error);
    assert(instanceCount);
    const std::array<float, 4> drawParams{6.0F, 0.0F, 0.0F, 0.0F};
    const std::array<DrawUniformValue, 1> drawParamsValue{{
        {.handle = drawParamsUniform, .values = drawParams},
    }};
    const std::array<ComputeBufferBinding, 2> indirectBindings{{
        {.stage = 0, .buffer = instanceCount, .access = ComputeAccess::Read},
        {.stage = 1,
         .buffer = indirectCommands,
         .access = ComputeAccess::Write},
    }};
    ComputeDispatch buildIndirect{
        .viewId = 0,
        .program = indirectProgram,
        .groupCountX = 1,
        .groupCountY = 1,
        .groupCountZ = 1,
        .uniforms = drawParamsValue,
        .buffers = indirectBindings,
    };
    assert(commands->dispatch(buildIndirect, error));
    assert(readback(true, false) > 0);
    assert(resources->destroyGpuBuffer(instanceCount));
  }

  assert(resources->destroyGpuBuffer(drawCount));
  assert(resources->destroyGpuBuffer(indirectCommands));
  assert(resources->destroyGpuBuffer(counter));
  assert(resources->destroyGpuBuffer(visible));
  assert(resources->destroyGpuBuffer(source));
  assert(resources->destroy(target.frameBuffer));
  assert(resources->destroy(target.color));
  assert(resources->destroy(staging));
  for (auto handle : handles) {
    assert(resources->destroy(handle));
  }
  assert(resources->destroy(cullParamsUniform));
  assert(resources->destroy(cullPlanesUniform));
  assert(resources->destroy(drawParamsUniform));
  assert(resources->destroy(gridUniform));
  assert(resources->destroy(rayUniform));
  assert(resources->destroy(atlasUniform));
  assert(resources->destroy(instancedProgram));
  assert(resources->destroy(cullProgram));
  assert(resources->destroy(clearProgram));
  assert(resources->destroy(indirectProgram));
  assert(resources->destroy(sampler));
  resources->clear();
  device.shutdown();
  std::cout << "PASS: Vulkan compute-written instances drive GPU instanced draws\n";
  return 0;
}
