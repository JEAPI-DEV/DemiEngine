#include "demi/runtime/render/backend/BgfxDrawBindings.h"
#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/backend/BgfxInstanceBufferPool.h"
#include "demi/runtime/render/backend/GpuResources.h"
#include "demi/runtime/render/backend/QuadBatch.h"
#include "demi/runtime/render/backend/RenderCommands.h"
#include "demi/runtime/render/bgfx3d/DirectionalShadow3D.h"
#include "demi/runtime/render/bgfx3d/FoliageBrickAtlas3D.h"
#include "demi/runtime/render/bgfx3d/FoliageBrickBindings3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.h"
#include "demi/runtime/render/bgfx3d/MeshPbrBindings3D.h"
#include "demi/runtime/render/bgfx3d/SceneLightBuffer3D.h"

#include <array>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

using namespace demi::runtime::render;

namespace {

class BindingLookup final : public BgfxResourceLookup {
public:
  mutable int uniformLookups = 0;
  mutable int textureLookups = 0;
  mutable int samplerLookups = 0;

  bgfx::UniformHandle bgfxUniform(UniformHandle handle) const override {
    ++uniformLookups;
    if (handle.generation != 1) {
      return BGFX_INVALID_HANDLE;
    }
    return {static_cast<std::uint16_t>(handle.index)};
  }
  bgfx::TextureHandle bgfxTexture(TextureHandle handle) const override {
    ++textureLookups;
    if (handle.generation != 1) {
      return BGFX_INVALID_HANDLE;
    }
    return {static_cast<std::uint16_t>(handle.index)};
  }
  bgfx::UniformHandle bgfxSampler(SamplerHandle handle) const override {
    ++samplerLookups;
    if (handle.generation != 1) {
      return BGFX_INVALID_HANDLE;
    }
    return {static_cast<std::uint16_t>(handle.index)};
  }
  bgfx::ProgramHandle bgfxProgram(ProgramHandle) const override {
    return BGFX_INVALID_HANDLE;
  }
  BgfxBufferReference bgfxBuffer(BufferHandle) const override { return {}; }
  bgfx::FrameBufferHandle bgfxFrameBuffer(FrameBufferHandle) const override {
    return BGFX_INVALID_HANDLE;
  }
};

class InstanceBatchCapture final : public RenderCommands {
public:
  std::uint32_t perDrawCapacity = 2;
  std::uint32_t remainingRecords = 20;
  std::size_t failAtSubmission = 0;
  std::vector<std::uint32_t> counts;
  std::vector<std::byte> records;

  std::uint32_t availableInstances(std::uint16_t,
                                   std::uint32_t requested) const override {
    return std::min({perDrawCapacity, remainingRecords, requested});
  }
  bool configureView2D(const View2DConfig &, std::string &) override {
    return true;
  }
  bool configureView3D(const View3DConfig &, std::string &) override {
    return true;
  }
  bool submit(const TransientDraw &, std::string &) override { return false; }
  bool submit(const BufferedDraw &, std::string &) override { return false; }
  bool submit(const InstancedBufferedDraw &draw, std::string &error) override {
    if (failAtSubmission == counts.size() + 1) {
      error = "injected instance submission failure";
      return false;
    }
    const auto count = static_cast<std::uint32_t>(draw.instances.data.size() /
                                                  draw.instances.stride);
    assert(count <= remainingRecords && count <= perDrawCapacity);
    counts.push_back(count);
    remainingRecords -= count;
    records.insert(records.end(), draw.instances.data.begin(),
                   draw.instances.data.end());
    return true;
  }
};

void testInstanceBatchSubmission() {
  std::array<std::array<float, 20>, 5> records{};
  for (std::size_t index = 0; index < records.size(); ++index) {
    records[index][0] = static_cast<float>(index);
  }
  const auto source = instanceData(std::span(records));
  InstancedBufferedDraw draw;
  draw.instances = source;
  std::string error;
  InstanceBatchCapture capture;
  const auto complete = capture.submitInstanceBatches(draw, error);
  assert(complete.complete && complete.submittedRecords == 5);
  assert(complete.submittedBatches == 3);
  assert((capture.counts == std::vector<std::uint32_t>{2, 2, 1}));
  assert(capture.records ==
         std::vector<std::byte>(source.data.begin(), source.data.end()));

  InstanceBatchCapture exhausted;
  exhausted.remainingRecords = 3;
  const auto partial = exhausted.submitInstanceBatches(draw, error);
  assert(!partial.complete && partial.submittedRecords == 3);
  assert(partial.submittedBatches == 2);
  assert(error.find("budget") != std::string::npos);
  assert(exhausted.records ==
         std::vector<std::byte>(source.data.begin(),
                                source.data.begin() + 3 * source.stride));

  InstanceBatchCapture failed;
  failed.failAtSubmission = 2;
  const auto rejected = failed.submitInstanceBatches(draw, error);
  assert(!rejected.complete && rejected.submittedRecords == 2);
  assert(rejected.submittedBatches == 1);
  assert(error == "injected instance submission failure");
  assert(failed.records.size() == 2 * source.stride);
  draw.instances.stride = 20;
  const auto invalid = failed.submitInstanceBatches(draw, error);
  assert(!invalid.complete && invalid.submittedRecords == 0);
}

void testDrawBindingResolution() {
  BindingLookup lookup;
  BgfxDrawBindings bindings;
  std::string error;
  std::array<float, 4> values{1, 2, 3, 4};
  std::array<DrawUniformValue, 2> uniforms{DrawUniformValue{{1, 1}, values, 1},
                                           DrawUniformValue{{2, 1}, values, 1}};
  assert(bindings.resolveUniforms(uniforms, lookup, error, "Test draw"));
  assert(lookup.uniformLookups == 2);
  assert(bindings.uniforms().size() == 2);
  assert(bindings.uniforms()[0].values.data() == values.data());

  // Resource generations are checked again even when the slot stays the same.
  uniforms.back().handle.generation = 2;
  assert(!bindings.resolveUniforms(uniforms, lookup, error, "Test draw"));
  assert(lookup.uniformLookups == 4 && bindings.uniforms().empty());
  uniforms.back().handle.generation = 1;
  values[0] = 5;
  assert(bindings.resolveUniforms(uniforms, lookup, error, "Test draw"));
  assert(bindings.uniforms()[0].values[0] == 5);

  std::array<DrawTextureBinding, 2> textures{
      DrawTextureBinding{1, {3, 1}, {4, 1}},
      DrawTextureBinding{2, {5, 1}, {6, 1}}};
  assert(bindings.resolveTextures(textures, lookup, 16, error));
  assert(lookup.textureLookups == 2 && lookup.samplerLookups == 2);
  assert(bindings.textures().size() == 2);
  textures.back().stage = 1;
  assert(!bindings.resolveTextures(textures, lookup, 16, error));
  assert(bindings.textures().empty());
  textures.back().stage = 16;
  assert(!bindings.resolveTextures(textures, lookup, 16, error));
  textures.back().stage = 0;
  assert(!bindings.resolveTextures(textures, lookup, 16, error));
  textures.back().stage = 2;
  textures.back().sampler.generation = 2;
  assert(!bindings.resolveTextures(textures, lookup, 16, error));
  textures.back().sampler.generation = 1;
  assert(bindings.resolveTextures(textures, lookup, 16, error));
  assert(bindings.resolveTextures({}, lookup, 16, error));
  assert(bindings.textures().empty());
}

class RecordingCommands final : public RenderCommands {
public:
  int dispatches = 0;
  int gpuDraws = 0;

  bool configureView2D(const View2DConfig &, std::string &) override {
    return true;
  }
  bool configureView3D(const View3DConfig &, std::string &) override {
    return true;
  }
  bool submit(const TransientDraw &, std::string &) override { return false; }
  bool submit(const BufferedDraw &, std::string &) override { return false; }
  bool submit(const InstancedBufferedDraw &, std::string &) override {
    return false;
  }
  bool submit(const GpuInstancedDraw &, std::string &) override {
    ++gpuDraws;
    return true;
  }
  bool dispatch(const ComputeDispatch &, std::string &) override {
    ++dispatches;
    return true;
  }
};

VertexLayout quadLayout() {
  return VertexLayout{.attributes = {
                          {.semantic = VertexSemantic::Position,
                           .components = 2,
                           .type = VertexElementType::Float},
                          {.semantic = VertexSemantic::TexCoord0,
                           .components = 2,
                           .type = VertexElementType::Float},
                          {.semantic = VertexSemantic::Color0,
                           .components = 4,
                           .type = VertexElementType::UInt8,
                           .normalized = true},
                      }};
}

} // namespace

int main() {
  testDrawBindingResolution();
  testInstanceBatchSubmission();
  BgfxGraphicsDevice graphics;
  std::string error;
  assert(graphics.initialize(
      GraphicsDeviceConfig{
          .api = GraphicsApi::Noop, .width = 64, .height = 64, .vsync = false},
      error));

  auto resources = createBgfxGpuResources();
  auto commands = createBgfxRenderCommands(*resources);
  assert(commands);

  assert(!commands->configureView2D(View2DConfig{.width = 0, .height = 64},
                                    error));
  assert(error.find("positive") != std::string::npos);
  assert(commands->configureView2D(
      View2DConfig{
          .id = 1, .width = 64, .height = 64, .clearRgba = 0x102030ffU},
      error));

  const std::array<std::byte, 4> white = {std::byte{0xff}, std::byte{0xff},
                                          std::byte{0xff}, std::byte{0xff}};
  const TextureHandle texture = resources->createTexture(
      TextureCreateInfo{.data = white, .debugName = "white"}, error);
  const SamplerHandle sampler = resources->createSampler("s_tex", error);
  const ProgramHandle program =
      resources->createBuiltinProgram(BuiltinProgram::Textured2D, error);
  const UniformHandle tint =
      resources->createUniform("u_testTint", UniformType::Vec4, 1, error);
  assert(texture);
  assert(sampler);
  assert(program);
  assert(tint);

  QuadBatch batch;
  assert(batch.add(QuadBatchKey{.texture = texture, .program = program},
                   Quad2D{.left = 4.0F,
                          .top = 8.0F,
                          .right = 20.0F,
                          .bottom = 24.0F,
                          .rgba = 0xff8040ffU}));
  assert(batch.draws().size() == 1);
  const auto &range = batch.draws().front();
  const auto vertexSpan =
      std::span<const QuadVertex>(batch.vertices()).subspan(range.firstVertex);
  const auto indexSpan = std::span<const std::uint16_t>(batch.indices())
                             .subspan(range.firstIndex, range.indexCount);
  const std::array<float, 4> tintValue{1.0F, 0.5F, 0.25F, 1.0F};
  const std::array<DrawUniformValue, 1> uniforms{{
      {.handle = tint, .values = tintValue},
  }};
  const TransientDraw draw{
      .viewId = 1,
      .vertices = std::as_bytes(vertexSpan),
      .vertexLayout = quadLayout(),
      .indices = indexSpan,
      .program = program,
      .texture = texture,
      .sampler = sampler,
      .uniforms = uniforms,
  };
  assert(commands->submit(draw, error));
  TransientDraw invalidUniformDraw = draw;
  const std::array<DrawUniformValue, 1> invalidUniforms{{
      {.handle = UniformHandle{}, .values = tintValue},
  }};
  invalidUniformDraw.uniforms = invalidUniforms;
  assert(!commands->submit(invalidUniformDraw, error));
  assert(error.find("invalid uniform") != std::string::npos);
  const BufferHandle vertexBuffer =
      resources->createBuffer({.kind = BufferKind::Vertex,
                               .data = std::as_bytes(vertexSpan),
                               .vertexLayout = quadLayout(),
                               .debugName = "test vertices"},
                              error);
  const BufferHandle indexBuffer =
      resources->createBuffer({.kind = BufferKind::Index16,
                               .data = std::as_bytes(indexSpan),
                               .debugName = "test indices"},
                              error);
  assert(vertexBuffer);
  assert(indexBuffer);

  {
    // Default virtual compute/GPU-instanced methods keep existing mocks valid
    // and fail explicitly when the backend cannot execute them.
    InstanceBatchCapture mock;
    RenderCommands &mockCommands = mock;
    ComputeDispatch unboundCompute;
    GpuInstancedDraw unboundDraw;
    assert(!mockCommands.dispatch(unboundCompute, error));
    assert(!mockCommands.submit(unboundDraw, error));
  }

  {
    const auto computeProgram = resources->createBuiltinComputeProgram(
        BuiltinComputeProgram::InstanceClear, error);
    assert(computeProgram);
    const std::array<std::byte, 16> computeInputData{};
    const auto computeInput = resources->createGpuBuffer(
        {.data = computeInputData,
         .byteSize = 16,
         .elementStride = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead,
         .debugName = "dispatch read"},
        error);
    const auto computeOutput = resources->createGpuBuffer(
        {.byteSize = 32,
         .elementStride = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite,
         .debugName = "dispatch write"},
        error);
    const auto computeReadWrite = resources->createGpuBuffer(
        {.byteSize = 32,
         .elementStride = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead |
                  GpuBufferUsage::computeWrite,
         .debugName = "dispatch read-write"},
        error);
    const auto indexOnly = resources->createGpuBuffer(
        {.byteSize = 8,
         .elementStride = 4,
         .usage = GpuBufferUsage::index32 | GpuBufferUsage::computeWrite,
         .debugName = "dispatch index"},
        error);
    assert(computeInput && computeOutput && computeReadWrite && indexOnly);

    const std::array<float, 4> dispatchValue{1, 2, 3, 4};
    const std::array<DrawUniformValue, 1> dispatchUniforms{{
        {.handle = tint, .values = dispatchValue},
    }};
    const std::array<ComputeBufferBinding, 2> readWriteBindings{{
        {.stage = 0, .buffer = computeInput, .access = ComputeAccess::Read},
        {.stage = 1, .buffer = computeOutput, .access = ComputeAccess::Write},
    }};
    ComputeDispatch validDispatch{
        .viewId = 1,
        .program = computeProgram,
        .groupCountX = 1,
        .groupCountY = 1,
        .groupCountZ = 1,
        .uniforms = dispatchUniforms,
        .buffers = readWriteBindings,
    };
    assert(commands->dispatch(validDispatch, error));

    auto invalid = validDispatch;
    invalid.program = program; // graphics program
    assert(!commands->dispatch(invalid, error));
    assert(error.find("compute program") != std::string::npos);

    invalid = validDispatch;
    invalid.viewId = bgfx::getCaps()->limits.maxViews;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("view id") != std::string::npos);

    invalid = validDispatch;
    invalid.groupCountX = 0;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("nonzero") != std::string::npos);
    invalid = validDispatch;
    invalid.groupCountY = 0;
    assert(!commands->dispatch(invalid, error));
    invalid = validDispatch;
    invalid.groupCountZ = 0;
    assert(!commands->dispatch(invalid, error));

    invalid = validDispatch;
    const std::array<DrawUniformValue, 1> invalidUniforms{{
        {.handle = UniformHandle{}, .values = dispatchValue},
    }};
    invalid.uniforms = invalidUniforms;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("invalid uniform") != std::string::npos);

    invalid = validDispatch;
    const std::array<ComputeBufferBinding, 1> staleBinding{{
        {.stage = 0, .buffer = GpuBufferHandle{}, .access = ComputeAccess::Read},
    }};
    invalid.buffers = staleBinding;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("stale GPU buffer") != std::string::npos);

    invalid = validDispatch;
    const std::array<ComputeBufferBinding, 1> readOnWrite{{
        {.stage = 0, .buffer = computeOutput, .access = ComputeAccess::Read},
    }};
    invalid.buffers = readOnWrite;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("usage") != std::string::npos);

    invalid = validDispatch;
    const std::array<ComputeBufferBinding, 1> writeOnRead{{
        {.stage = 0, .buffer = computeInput, .access = ComputeAccess::Write},
    }};
    invalid.buffers = writeOnRead;
    assert(!commands->dispatch(invalid, error));

    invalid = validDispatch;
    const std::array<ComputeBufferBinding, 1> readWriteOnRead{{
        {.stage = 0, .buffer = computeInput, .access = ComputeAccess::ReadWrite},
    }};
    invalid.buffers = readWriteOnRead;
    assert(!commands->dispatch(invalid, error));

    const std::array<ComputeBufferBinding, 1> readWriteBinding{{
        {.stage = 0,
         .buffer = computeReadWrite,
         .access = ComputeAccess::ReadWrite},
    }};
    invalid = validDispatch;
    invalid.buffers = readWriteBinding;
    assert(commands->dispatch(invalid, error));

    invalid = validDispatch;
    const std::array<ComputeBufferBinding, 2> duplicateStages{{
        {.stage = 0, .buffer = computeInput, .access = ComputeAccess::Read},
        {.stage = 0, .buffer = computeReadWrite, .access = ComputeAccess::Read},
    }};
    invalid.buffers = duplicateStages;
    assert(!commands->dispatch(invalid, error));
    assert(error.find("same stage") != std::string::npos);

    const auto bindingLimit = bgfx::getCaps()->limits.maxComputeBindings;
    if (bindingLimit <= 255) {
      invalid = validDispatch;
      const std::array<ComputeBufferBinding, 1> outOfRange{{
          {.stage = static_cast<std::uint8_t>(bindingLimit),
           .buffer = computeInput,
           .access = ComputeAccess::Read},
      }};
      invalid.buffers = outOfRange;
      assert(!commands->dispatch(invalid, error));
      assert(error.find("stage") != std::string::npos);
    }

    invalid = validDispatch;
    invalid.buffers = {};
    assert(commands->dispatch(invalid, error));

    assert(resources->destroy(computeProgram));
    validDispatch.program = computeProgram;
    assert(!commands->dispatch(validDispatch, error));
    assert(error.find("stale program") != std::string::npos);

    assert(resources->destroyGpuBuffer(computeInput));
    assert(resources->destroyGpuBuffer(computeOutput));
    assert(resources->destroyGpuBuffer(computeReadWrite));
    assert(resources->destroyGpuBuffer(indexOnly));
  }

  {
    const auto computeProgram = resources->createBuiltinComputeProgram(
        BuiltinComputeProgram::InstanceClear, error);
    assert(computeProgram);

    std::array<std::array<float, 16>, 2> gpuTransforms{};
    gpuTransforms[0] = {1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F,
                         0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F};
    gpuTransforms[1] = gpuTransforms[0];
    gpuTransforms[1][12] = 2.0F;
    const auto instanceBytes =
        std::as_bytes(std::span<const std::array<float, 16>>(gpuTransforms));
    const auto gpuInstances = resources->createGpuBuffer(
        {.data = instanceBytes,
         .byteSize = static_cast<std::uint32_t>(instanceBytes.size()),
         .elementStride = 64,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::cpuUpdate,
         .debugName = "GPU instance records"},
        error);
    const auto indirectCommands = resources->createGpuBuffer(
        {.byteSize = 32,
         .elementStride = 16,
         .usage = GpuBufferUsage::indirect | GpuBufferUsage::computeWrite,
         .debugName = "GPU indirect commands"},
        error);
    const auto indirectCount = resources->createGpuBuffer(
        {.byteSize = 4,
         .elementStride = 4,
         .usage = GpuBufferUsage::index32 | GpuBufferUsage::indirect |
                  GpuBufferUsage::computeWrite,
         .debugName = "GPU indirect count"},
        error);
    const auto indexGpuBuffer = resources->createGpuBuffer(
        {.byteSize = 8,
         .elementStride = 4,
         .usage = GpuBufferUsage::index32 | GpuBufferUsage::computeWrite,
         .debugName = "GPU index records"},
        error);
    assert(gpuInstances && indirectCommands && indirectCount &&
           indexGpuBuffer);

    const GpuInstancedDraw gpuDraw{
        .viewId = 1,
        .vertices = {.handle = vertexBuffer, .count = 4},
        .indices = {.handle = indexBuffer, .count = 6},
        .program = program,
        .texture = texture,
        .sampler = sampler,
        .state = {.blend = BlendMode::Alpha},
        .instances = {.buffer = gpuInstances,
                       .first = 0,
                       .count = 2,
                       .stride = 64},
    };
    assert(commands->submit(gpuDraw, error));

    auto indirectDraw = gpuDraw;
    indirectDraw.indirect = {.commands = indirectCommands,
                               .first = 0,
                               .count = 1};
    assert(commands->submit(indirectDraw, error));

    auto countDraw = gpuDraw;
    countDraw.indirect = {.commands = indirectCommands,
                            .first = 0,
                            .count = 1,
                            .countBuffer = indirectCount,
                            .countIndex = 0,
                            .maxCount = 1};
    assert(commands->submit(countDraw, error));

    auto invalid = gpuDraw;
    invalid.program = computeProgram;
    assert(!commands->submit(invalid, error));
    assert(error.find("compute program") != std::string::npos);

    invalid = gpuDraw;
    invalid.vertices.handle = {};
    assert(!commands->submit(invalid, error));
    assert(error.find("non-vertex") != std::string::npos);

    invalid = gpuDraw;
    invalid.indices.handle = {};
    assert(!commands->submit(invalid, error));
    assert(error.find("non-index") != std::string::npos);

    invalid = gpuDraw;
    invalid.instances.stride = 0;
    assert(!commands->submit(invalid, error));
    assert(error.find("stride") != std::string::npos);
    invalid.instances.stride = 20;
    assert(!commands->submit(invalid, error));
    invalid.instances.stride = 48;
    assert(!commands->submit(invalid, error));

    invalid = gpuDraw;
    invalid.instances.count = 0;
    assert(!commands->submit(invalid, error));
    assert(error.find("at least one instance") != std::string::npos);
    invalid.instances.count = 3;
    assert(!commands->submit(invalid, error));
    assert(error.find("exceeds") != std::string::npos);
    invalid.instances.count = 2;
    invalid.instances.first = 1;
    assert(!commands->submit(invalid, error));

    invalid = gpuDraw;
    invalid.instances.buffer = indexGpuBuffer;
    assert(!commands->submit(invalid, error));
    assert(error.find("non-vertex") != std::string::npos);

    invalid = gpuDraw;
    invalid.instances.buffer = GpuBufferHandle{};
    assert(!commands->submit(invalid, error));

    invalid = gpuDraw;
    invalid.indirect = {.commands = gpuInstances, .first = 0, .count = 1};
    assert(!commands->submit(invalid, error));
    assert(error.find("non-indirect") != std::string::npos);

    invalid = gpuDraw;
    invalid.indirect = {.commands = indirectCommands,
                         .first = 0,
                         .count = 0};
    assert(!commands->submit(invalid, error));
    assert(error.find("exceeds") != std::string::npos);

    invalid = gpuDraw;
    invalid.indirect = {.commands = indirectCommands,
                         .first = 1,
                         .count = 1};
    assert(!commands->submit(invalid, error));

    invalid = gpuDraw;
    invalid.indirect = {.commands = indirectCommands,
                         .first = 0,
                         .count = 1,
                         .countBuffer = gpuInstances};
    assert(!commands->submit(invalid, error));
    assert(error.find("count") != std::string::npos);

    invalid = gpuDraw;
    invalid.indirect = {.commands = indirectCommands,
                         .first = 0,
                         .count = 1,
                         .countBuffer = indirectCount,
                         .countIndex = 1};
    assert(!commands->submit(invalid, error));
    assert(error.find("count index") != std::string::npos);

    invalid = gpuDraw;
    invalid.indirect = {.commands = indirectCommands,
                         .first = 0,
                         .count = 1,
                         .countBuffer = indirectCount,
                         .countIndex = 0,
                         .maxCount = 2};
    assert(!commands->submit(invalid, error));
    assert(error.find("maximum count") != std::string::npos);

    invalid = gpuDraw;
    invalid.indirect = {.commands = GpuBufferHandle{},
                         .first = 0,
                         .count = 1,
                         .countBuffer = indirectCount};
    assert(!commands->submit(invalid, error));
    assert(error.find("requires an indirect command buffer") !=
           std::string::npos);

    invalid = gpuDraw;
    const std::array<DrawUniformValue, 1> invalidDrawUniforms{{
        {.handle = UniformHandle{}, .values = tintValue},
    }};
    invalid.uniforms = invalidDrawUniforms;
    assert(!commands->submit(invalid, error));
    assert(error.find("invalid uniform") != std::string::npos);

    assert(resources->destroyGpuBuffer(gpuInstances));
    assert(!commands->submit(gpuDraw, error));
    assert(error.find("stale") != std::string::npos);

    assert(resources->destroy(computeProgram));
    assert(resources->destroyGpuBuffer(indirectCommands));
    assert(resources->destroyGpuBuffer(indirectCount));
    assert(resources->destroyGpuBuffer(indexGpuBuffer));
  }

  {
    // The decorator chain must forward compute dispatches and GPU-instanced
    // draws rather than falling back to the base defaults.
    RecordingCommands recorder;
    ComputeDispatch dispatch;
    GpuInstancedDraw gpuDraw;

    SceneLightBuffer3D lightBindings(*resources, recorder);
    assert(lightBindings.dispatch(dispatch, error));
    assert(lightBindings.submit(gpuDraw, error));
    assert(recorder.dispatches == 1 && recorder.gpuDraws == 1);

    DirectionalShadow3D shadowBindings(*resources, recorder);
    assert(shadowBindings.dispatch(dispatch, error));
    assert(shadowBindings.submit(gpuDraw, error));
    assert(recorder.dispatches == 2 && recorder.gpuDraws == 2);

    MeshPbrBindings3D pbrBindings(
        *resources, recorder,
        [](std::string_view, ImageMipSemantic) { return TextureView2D{}; });
    assert(pbrBindings.dispatch(dispatch, error));
    assert(pbrBindings.submit(gpuDraw, error));
    assert(recorder.dispatches == 3 && recorder.gpuDraws == 3);

    FoliageBrickAtlas3D atlas(*resources);
    FoliageVoxelVolume3D volume;
    volume.bounds = {{0, 0, 0}, {2, 2, 2}};
    volume.cellSize = 1;
    volume.dimensions = {2, 2, 2};
    volume.cells = {0, 0, 0, 0, 0xffffffffU, 0xffffffffU, 0xffffffffU, 0};
    FoliageVoxelBrick3D brick(atlas);
    assert(brick.upload(volume, error));
    BgfxCameraFrame3D frame;
    FoliageBrickBindings3D foliageBindings(recorder, {}, {}, {}, frame);
    foliageBindings.bind(brick);
    assert(foliageBindings.dispatch(dispatch, error));
    gpuDraw.texture = brick.texture;
    assert(foliageBindings.submit(gpuDraw, error));
    assert(recorder.dispatches == 4 && recorder.gpuDraws == 4);
  }
  const BufferedDraw buffered{
      .viewId = 1,
      .vertices = {.handle = vertexBuffer, .count = 4},
      .indices = {.handle = indexBuffer, .count = 6},
      .program = program,
      .texture = texture,
      .sampler = sampler,
      .state = {.blend = BlendMode::Alpha},
  };
  assert(commands->submit(buffered, error));
  const std::array<std::array<float, 16>, 2> transforms{{
      {1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F,
       0.0F, 0.0F, 0.0F, 1.0F},
      {1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F,
       2.0F, 0.0F, 0.0F, 1.0F},
  }};
  const InstancedBufferedDraw instanced{
      .viewId = 1,
      .vertices = {.handle = vertexBuffer, .count = 4},
      .indices = {.handle = indexBuffer, .count = 6},
      .program = program,
      .texture = texture,
      .sampler = sampler,
      .state = {.blend = BlendMode::Alpha},
      .instances =
          instanceData(std::span<const std::array<float, 16>>(transforms)),
  };
  assert(commands->submit(instanced, error));
  // Per-instance shader data occupies explicit records alongside its matrix.
  struct TerrainInstance {
    std::array<float, 16> transform;
    std::array<float, 4> patch;
  };
  static_assert(sizeof(TerrainInstance) == 80);
  const std::array<TerrainInstance, 2> terrainInstances{{
      {transforms[0], {0.0F, 0.0F, 1.0F, 0.0F}},
      {transforms[1], {8.0F, 0.0F, 1.0F, 0.0F}},
  }};
  auto generic = instanced;
  generic.instances = instanceData(std::span(terrainInstances));
  assert(generic.instances.stride == 80);
  assert(commands->availableInstances(generic.instances.stride, 2) == 2);
  assert(commands->submit(generic, error));
  const std::array<std::array<float, 24>, 2> wideInstances{};
  generic.instances = instanceData(std::span(wideInstances));
  assert(generic.instances.stride == 96);
  assert(commands->submit(generic, error));
  generic.instances.stride = 0;
  assert(!commands->submit(generic, error));
  generic.instances.stride = 20;
  assert(!commands->submit(generic, error));
  generic.instances = {.data =
                           std::as_bytes(std::span(terrainInstances)).first(79),
                       .stride = 80};
  assert(!commands->submit(generic, error));
  assert(commands->availableInstances(0, 1) == 0);
  assert(commands->availableInstances(20, 1) == 0);
  assert(commands->availableInstances(80, 0) == 0);
  // Availability reports bounded dedicated upload chunks, not a 16-bit count.
  assert(commands->availableInstances(80, UINT32_MAX) < UINT32_MAX);

  // A source larger than the shared transient arena still draws in bounded
  // instanced chunks across several passes. UI keeps its transient capacity,
  // and the same dedicated ranges become reusable only after native frame end.
  const std::vector<std::array<float, 16>> largeCopies(150000, transforms[0]);
  auto large = instanced;
  large.instances = instanceData(std::span(largeCopies));
  for (int frameIndex = 0; frameIndex < 2; ++frameIndex) {
    const auto uiCapacity = bgfx::getAvailInstanceDataBuffer(1000000, 64);
    assert(commands->submit(large, error));
    assert(commands->submit(large, error));
    assert(bgfx::getAvailInstanceDataBuffer(1000000, 64) == uiCapacity);
    assert(commands->submit(draw, error));
    static_cast<void>(graphics.endFrame());
  }


  {
    const BgfxRenderCommandsOptions budget{.instanceBufferBudgetBytes = 1024,
                                            .instanceBufferChunkBytes = 256};
    auto bounded = createBgfxRenderCommands(*resources, budget, &error);
    assert(bounded);
    const auto uiCapacity = bgfx::getAvailInstanceDataBuffer(1000000, 64);
    const std::vector<std::array<float, 16>> tooMany(17, transforms[0]);
    auto rejected = instanced;
    rejected.instances = instanceData(std::span(tooMany));
    assert(!bounded->submit(rejected, error));
    assert(error.find("instanceBufferBudgetBytes") != std::string::npos);
    assert(bgfx::getAvailInstanceDataBuffer(1000000, 64) == uiCapacity);
    // The complete configured capacity must remain available after rejection:
    // a partially uploaded failed prefix would make this next draw fail.
    const std::vector<std::array<float, 16>> exactlyBudget(16, transforms[0]);
    auto accepted = instanced;
    accepted.instances = instanceData(std::span(exactlyBudget));
    assert(bounded->submit(accepted, error));
    assert(bounded->availableInstances(64, 1) == 0);
    assert(bgfx::getAvailInstanceDataBuffer(1000000, 64) == uiCapacity);
    assert(commands->submit(draw, error));
    static_cast<void>(graphics.endFrame());
    assert(bounded->submit(accepted, error));
    static_cast<void>(graphics.endFrame());
    assert(!createBgfxRenderCommands(*resources,
        {.instanceBufferBudgetBytes = 1024, .instanceBufferChunkBytes = 0}, &error));
  }

  const auto extraSampler = resources->createSampler("s_extra", error);
  std::array<DrawTextureBinding, 1> extra{
      {{.stage = 1, .texture = texture, .sampler = extraSampler}}};
  auto textured = buffered;
  textured.textures = extra;
  auto texturedInstances = instanced;
  texturedInstances.textures = extra;
  assert(commands->submit(textured, error) &&
         commands->submit(texturedInstances, error));
  extra[0].stage = 0;
  assert(!commands->submit(textured, error));
  extra[0].stage = 1;
  const std::array<DrawTextureBinding, 2> duplicate{extra[0], extra[0]};
  textured.textures = duplicate;
  assert(!commands->submit(textured, error));
  textured.textures = extra;
  assert(resources->destroy(extraSampler));
  assert(!commands->submit(textured, error) &&
         !commands->submit(texturedInstances, error));
  InstancedBufferedDraw noInstances = instanced;
  noInstances.instances = {};
  assert(!commands->submit(noInstances, error));
  assert(error.find("at least one instance record") != std::string::npos);
  BufferedDraw mismatched = buffered;
  mismatched.indices.handle = vertexBuffer;
  assert(!commands->submit(mismatched, error));
  assert(error.find("non-index") != std::string::npos);
  BufferedDraw empty = buffered;
  empty.vertices.count = 0;
  assert(!commands->submit(empty, error));
  assert(error.find("must not be empty") != std::string::npos);
  static_cast<void>(graphics.endFrame());

  assert(resources->destroy(texture));
  assert(!commands->submit(draw, error));
  assert(error.find("stale texture") != std::string::npos);
  assert(resources->destroy(vertexBuffer));
  assert(!commands->submit(buffered, error));
  assert(error.find("stale or non-vertex") != std::string::npos);

  assert(resources->destroy(program));
  assert(resources->destroy(sampler));
  assert(resources->destroy(tint));
  assert(resources->destroy(indexBuffer));
  auto retainedPool = std::make_unique<BgfxInstanceBufferPool>(
      BgfxRenderCommandsOptions{.instanceBufferBudgetBytes = 1024,
                                 .instanceBufferChunkBytes = 256});
  BgfxInstanceBufferPool::Allocation allocation;
  const auto retainedData = instanceData(std::span(transforms));
  assert(retainedPool->upload(retainedData.stride, retainedData.data, allocation, error));
  static_cast<void>(graphics.endFrame());
  resources->clear();
  // Commands and their dedicated pools can outlive a native context. They must
  // never reuse/destroy old numeric handles after a new context allocates them.
  graphics.shutdown();
  assert(commands->availableInstances(64, 1) == 0);
  assert(graphics.initialize({.api = GraphicsApi::Noop, .width = 64, .height = 64}, error));
  assert(retainedPool->upload(retainedData.stride, retainedData.data, allocation, error));
  assert(retainedPool->residentBytes() == 256 && retainedPool->frameChunks() == 1);
  commands.reset();
  assert(retainedPool->upload(retainedData.stride, retainedData.data, allocation, error));
  assert(retainedPool->frameChunks() == 2);
  resources.reset();
  retainedPool.reset();
  static_cast<void>(graphics.endFrame());
  graphics.shutdown();
  return 0;
}
