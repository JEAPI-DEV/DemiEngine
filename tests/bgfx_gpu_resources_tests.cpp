#include "demi/runtime/render/backend/BgfxFrameSerial.h"
#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/backend/BgfxProfileCallback.h"
#include "demi/runtime/render/backend/BgfxResourceLookup.h"
#include "demi/runtime/render/backend/GpuResources.h"
#include "demi/runtime/render/backend/RenderCommands.h"

#include <array>
#include <bgfx/bgfx.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstddef>
#include <string>
#include <thread>
#include <vector>

using namespace demi::runtime::render;

int main() {
  auto callback = makeBgfxProfileCallback();
  std::thread renderThread([&] {
    assert(callback->cacheReadSize(17) == 0);
    callback->cacheWrite(17, nullptr, 0);
    assert(callback->cacheReadSize(23) == 0);
    callback->cacheWrite(23, nullptr, 0);
  });
  renderThread.join();
  const auto pipeline = takeBgfxPipelineStatistics(callback.get());
  assert(pipeline.preparations == 2);
  assert(pipeline.totalMilliseconds >= pipeline.maximumMilliseconds);
  assert(takeBgfxPipelineStatistics(callback.get()).preparations == 0);
  assert(takeBgfxPipelineStatistics(nullptr).preparations == 0);
  BgfxGraphicsDevice graphics;
  std::string error;
  assert(graphics.initialize(
      GraphicsDeviceConfig{
          .api = GraphicsApi::Noop, .width = 64, .height = 64, .vsync = false},
      error));
  auto resources = createBgfxGpuResources();
  const auto limits = resources->limits();
  const auto *nativeCaps = bgfx::getCaps();
  assert(nativeCaps != nullptr);
  assert(limits.maxTextureSize == nativeCaps->limits.maxTextureSize);
  assert(limits.maxTextureSamplers == nativeCaps->limits.maxTextureSamplers);
  assert(limits.maxTextureLayers == nativeCaps->limits.maxTextureLayers);
  assert(limits.maxFrameBufferAttachments ==
         nativeCaps->limits.maxFBAttachments);
  assert(limits.supportsMultisampleCountQuery ==
         (bgfx::getRendererType() == bgfx::RendererType::Vulkan));
  const auto firstPalette = reserveBgfxClearPalette(2);
  const auto secondPalette = reserveBgfxClearPalette(2);
  assert(firstPalette && *firstPalette == 0);
  assert(secondPalette && *secondPalette == 2);
  assert(!reserveBgfxClearPalette(255));
  assert(reserveBgfxClearPalette(1) == 4);
  assert(limits.supportsInstancing ==
         ((nativeCaps->supported & BGFX_CAPS_INSTANCING) != 0));
  // Noop advertises bgfx caps but executes nothing, so the engine limits must
  // never present compute or indirect draw as available there.
  assert(!limits.supportsCompute);
  assert(!limits.supportsDrawIndirect);
  assert(!limits.supportsDrawIndirectCount);
  assert(limits.maxComputeBindings == 0);
  for (const auto &[format, nativeFormat] : std::array{
           std::pair{TextureFormat::R32F, bgfx::TextureFormat::R32F},
           std::pair{TextureFormat::RGBA32F, bgfx::TextureFormat::RGBA32F},
           std::pair{TextureFormat::RGBA8, bgfx::TextureFormat::RGBA8}}) {
    const auto capabilities = resources->textureCapabilities(format);
    const auto supported = nativeCaps->formats[nativeFormat];
    assert(capabilities.sampled2D ==
           ((supported & (BGFX_CAPS_FORMAT_TEXTURE_2D |
                          BGFX_CAPS_FORMAT_TEXTURE_2D_EMULATED)) != 0));
    assert(capabilities.vertexSampling ==
           ((supported & BGFX_CAPS_FORMAT_TEXTURE_VERTEX) != 0));
    assert(capabilities.renderTarget ==
           ((supported & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0));
    assert(capabilities.multisampleRenderTarget ==
           ((supported & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER_MSAA) != 0));
    assert(capabilities.sampledMultisample ==
           ((supported & BGFX_CAPS_FORMAT_TEXTURE_MSAA) != 0));
  }
  assert(!resources->textureCapabilities(static_cast<TextureFormat>(-1))
              .sampled2D);

  assert(!resources->createTexture({.layers = 0}, error));
  const bool arraysSupported =
      resources->textureCapabilities(TextureFormat::RGBA8).sampledArray;
  assert(arraysSupported ==
         ((nativeCaps->supported & BGFX_CAPS_TEXTURE_2D_ARRAY) != 0 &&
          resources->textureCapabilities(TextureFormat::RGBA8).sampled2D));
  if (arraysSupported && limits.maxTextureLayers >= 2) {
    const auto array = resources->createTexture(
        {.width = 2, .height = 2, .generateMipmaps = true, .layers = 2}, error);
    assert(array);
    const std::array<std::byte, 4> pixel{};
    assert(resources->updateTexture(
        array, {.width = 1, .height = 1, .data = pixel, .layer = 1, .mip = 1},
        error));
    assert(!resources->updateTexture(
        array, {.width = 1, .height = 1, .data = pixel, .layer = 2, .mip = 1},
        error));
    assert(!resources->updateTexture(
        array, {.width = 1, .height = 1, .data = pixel, .layer = 1, .mip = 2},
        error));
    assert(!resources->updateTexture(
        array,
        {.x = 1, .width = 1, .height = 1, .data = pixel, .layer = 1, .mip = 1},
        error));
    assert(resources->destroy(array));
    std::vector<std::byte> layersAndMips(40);
    const auto immutable = resources->createTexture({.width = 2,
                                                     .height = 2,
                                                     .data = layersAndMips,
                                                     .generateMipmaps = true,
                                                     .layers = 2},
                                                    error);
    assert(immutable);
    assert(!resources->updateTexture(
        immutable, {.width = 1, .height = 1, .data = pixel, .layer = 1},
        error));
    assert(resources->destroy(immutable));
    layersAndMips.pop_back();
    assert(!resources->createTexture({.width = 2,
                                      .height = 2,
                                      .data = layersAndMips,
                                      .generateMipmaps = true,
                                      .layers = 2},
                                     error));
    assert(
        !resources->createTexture({.renderTarget = true, .layers = 2}, error));
  }

  const std::array<float, 4> heights{1.0F, 2.0F, 3.0F, 4.0F};
  const auto heightBytes = std::as_bytes(std::span(heights));
  const auto heightTexture =
      resources->createTexture({.width = 2,
                                .height = 2,
                                .format = TextureFormat::R32F,
                                .filter = TextureFilter::Nearest},
                               error);
  assert(heightTexture);
  assert(resources->updateTexture(
      heightTexture, {.width = 2, .height = 2, .data = heightBytes}, error));
  const std::array<float, 1> patch{5.0F};
  assert(resources->updateTexture(heightTexture,
                                  {.x = 1,
                                   .y = 1,
                                   .width = 1,
                                   .height = 1,
                                   .data = std::as_bytes(std::span(patch))},
                                  error));
  assert(!resources->updateTexture(
      heightTexture, {.width = 1, .height = 1, .data = heightBytes}, error));
  assert(!resources->updateTexture(heightTexture,
                                   {.x = 2,
                                    .width = 1,
                                    .height = 1,
                                    .data = std::as_bytes(std::span(patch))},
                                   error));
  assert(!resources->createTexture({.width = 2,
                                    .height = 2,
                                    .format = TextureFormat::R32F,
                                    .data = std::as_bytes(std::span(patch))},
                                   error));
  const auto immutableHeightTexture =
      resources->createTexture({.width = 2,
                                .height = 2,
                                .format = TextureFormat::R32F,
                                .data = heightBytes},
                               error);
  assert(immutableHeightTexture);
  assert(!resources->updateTexture(
      immutableHeightTexture, {.width = 2, .height = 2, .data = heightBytes},
      error));
  const std::array<float, 5> heightMips{};
  const auto mipTexture =
      resources->createTexture({.width = 2,
                                .height = 2,
                                .format = TextureFormat::R32F,
                                .data = std::as_bytes(std::span(heightMips)),
                                .generateMipmaps = true},
                               error);
  assert(mipTexture);
  assert(!resources->createTexture({.width = 2,
                                    .height = 2,
                                    .format = TextureFormat::R32F,
                                    .data = heightBytes,
                                    .generateMipmaps = true},
                                   error));
  assert(resources->destroy(mipTexture));
  assert(resources->destroy(immutableHeightTexture));
  assert(resources->destroy(heightTexture));
  assert(!resources->updateTexture(
      heightTexture, {.width = 2, .height = 2, .data = heightBytes}, error));

  const std::array<std::byte, 16> pixels{};
  const TextureHandle texture =
      resources->createTexture(TextureCreateInfo{.width = 2,
                                                 .height = 2,
                                                 .format = TextureFormat::RGBA8,
                                                 .data = pixels,
                                                 .debugName = "test texture"},
                               error);
  assert(texture);
  const auto srgbTexture =
      resources->createTexture({.width = 2,
                                .height = 2,
                                .format = TextureFormat::RGBA8,
                                .data = pixels,
                                .srgb = true},
                               error);
  assert(srgbTexture);
  assert(resources->destroy(srgbTexture));
  assert(!resources->createTexture(
      {.width = 2, .height = 2, .format = TextureFormat::R32F, .srgb = true},
      error));
  assert(error.find("sRGB") != std::string::npos);
  const std::array<float, 16> lightData{1, 2, 3, 8, 1, .5F, 0, 2};
  const auto lightBytes = std::as_bytes(std::span(lightData));
  const auto lights = resources->createTexture(
      {.width = 4, .height = 1, .format = TextureFormat::RGBA32F}, error);
  assert(lights);
  assert(resources->updateTexture(
      lights, {.width = 4, .height = 1, .data = lightBytes}, error));
  assert(!resources->updateTexture(
      lights, {.width = 4, .height = 1, .data = pixels}, error));
  assert(!resources->updateTexture(
      lights, {.x = 1, .width = 4, .height = 1, .data = lightBytes}, error));
  assert(resources->destroy(lights));
  const auto immutable =
      resources->createTexture({.width = 4,
                                .height = 1,
                                .format = TextureFormat::RGBA32F,
                                .data = lightBytes},
                               error);
  assert(immutable);
  assert(!resources->updateTexture(
      immutable, {.width = 4, .height = 1, .data = lightBytes}, error));
  assert(resources->destroy(immutable));

  for (const auto builtin :
       {BuiltinProgram::Terrain3D, BuiltinProgram::Terrain3DDirectional}) {
    const auto program = resources->createBuiltinProgram(builtin, error);
    assert(program);
    assert(resources->destroy(program));
  }

  {
    auto *lookup = dynamic_cast<BgfxResourceLookup *>(resources.get());
    assert(lookup != nullptr);
    assert(resources->gpuBufferBytes() == 0);

    const std::array<std::byte, 32> vertexData{};
    const auto updatedVertexData = [] {
      std::array<std::byte, 32> bytes{};
      bytes[0] = std::byte{7};
      return bytes;
    }();
    const auto dynamicVertex = resources->createGpuBuffer(
        {.data = vertexData,
         .byteSize = 32,
         .elementStride = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::cpuUpdate,
         .debugName = "dynamic GPU vertices"},
        error);
    assert(dynamicVertex);
    assert(resources->gpuBufferBytes() == 32);
    const auto dynamicRef = lookup->bgfxGpuBuffer(dynamicVertex);
    assert(dynamicRef);
    assert(dynamicRef.kind == BgfxGpuBufferKind::DynamicVertex);
    assert(dynamicRef.byteSize == 32 && dynamicRef.elementStride == 16);
    assert(hasGpuBufferUsage(dynamicRef.usage, GpuBufferUsage::vertex));
    assert(resources->updateGpuBuffer(dynamicVertex, updatedVertexData, error));
    const std::array<std::byte, 33> oversized{};
    assert(!resources->updateGpuBuffer(dynamicVertex, oversized, error));
    assert(!resources->updateGpuBuffer(dynamicVertex, {}, error));

    const std::array<std::byte, 16> computeInputData{};
    const auto computeInput = resources->createGpuBuffer(
        {.data = computeInputData,
         .byteSize = 16,
         .elementStride = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead,
         .debugName = "compute read"},
        error);
    assert(computeInput);
    assert(resources->gpuBufferBytes() == 48);
    const auto inputRef = lookup->bgfxGpuBuffer(computeInput);
    assert(inputRef.kind == BgfxGpuBufferKind::Vertex);
    assert(hasGpuBufferUsage(inputRef.usage, GpuBufferUsage::computeRead));
    assert(!resources->updateGpuBuffer(computeInput, computeInputData, error));

    const auto computeOutput = resources->createGpuBuffer(
        {.byteSize = 64,
         .elementStride = 64,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite,
         .debugName = "compute write"},
        error);
    assert(computeOutput);
    assert(resources->gpuBufferBytes() == 112);
    const auto outputRef = lookup->bgfxGpuBuffer(computeOutput);
    assert(outputRef.kind == BgfxGpuBufferKind::DynamicVertex);
    assert(hasGpuBufferUsage(outputRef.usage, GpuBufferUsage::computeWrite));
    assert(!resources->updateGpuBuffer(computeOutput, vertexData, error));
    assert(error.find("Compute-write") != std::string::npos);

    const auto indexBuffer =
        resources->createGpuBuffer({.data = computeInputData,
                                    .byteSize = 16,
                                    .elementStride = 4,
                                    .usage = GpuBufferUsage::index32,
                                    .debugName = "index32"},
                                   error);
    assert(indexBuffer);
    assert(lookup->bgfxGpuBuffer(indexBuffer).kind ==
           BgfxGpuBufferKind::Index32);
    const auto dynamicIndex = resources->createGpuBuffer(
        {.byteSize = 8,
         .elementStride = 4,
         .usage = GpuBufferUsage::index32 | GpuBufferUsage::computeWrite,
         .debugName = "compute index32"},
        error);
    assert(dynamicIndex);
    assert(lookup->bgfxGpuBuffer(dynamicIndex).kind ==
           BgfxGpuBufferKind::DynamicIndex32);
    const auto indirectBuffer = resources->createGpuBuffer(
        {.byteSize = 64,
         .elementStride = 16,
         .usage = GpuBufferUsage::indirect | GpuBufferUsage::computeWrite,
         .debugName = "indirect commands"},
        error);
    assert(indirectBuffer);
    const auto indirectRef = lookup->bgfxGpuBuffer(indirectBuffer);
    assert(indirectRef.kind == BgfxGpuBufferKind::Indirect);
    assert(indirectRef.byteSize == 64);
    assert(indirectRef.elementStride == sizeof(DrawIndexedIndirectCommand3D));
    const auto indirectCount = resources->createGpuBuffer(
        {.byteSize = 4,
         .elementStride = 4,
         .usage = GpuBufferUsage::index32 | GpuBufferUsage::indirect |
                  GpuBufferUsage::computeWrite,
         .debugName = "indirect count"},
        error);
    assert(indirectCount);
    assert(lookup->bgfxGpuBuffer(indirectCount).kind ==
           BgfxGpuBufferKind::Index32);
    assert(resources->gpuBufferBytes() == 112 + 16 + 8 + 64 + 4);

    // Invalid usage, storage and CPU-authoring combinations are rejected.
    assert(!resources->createGpuBuffer({.usage = {}}, error));
    assert(error.find("usage") != std::string::npos);
    assert(!resources->createGpuBuffer(
        {.byteSize = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::index32},
        error));
    assert(error.find("combine") != std::string::npos);
    assert(!resources->createGpuBuffer(
        {.usage = GpuBufferUsage::computeRead | GpuBufferUsage::computeWrite},
        error));
    assert(!resources->createGpuBuffer(
        {.byteSize = 0, .usage = GpuBufferUsage::vertex}, error));
    assert(!resources->createGpuBuffer(
        {.data = vertexData, .byteSize = 16, .usage = GpuBufferUsage::vertex},
        error));
    assert(!resources->createGpuBuffer(
        {.byteSize = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead},
        error));
    assert(error.find("initial data") != std::string::npos);
    assert(!resources->createGpuBuffer(
        {.byteSize = 16,
         .elementStride = 0,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite},
        error));
    assert(!resources->createGpuBuffer(
        {.byteSize = 20,
         .elementStride = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite},
        error));
    assert(!resources->createGpuBuffer(
        {.byteSize = 6,
         .elementStride = 4,
         .usage = GpuBufferUsage::index32 | GpuBufferUsage::computeWrite},
        error));
    assert(!resources->createGpuBuffer(
        {.byteSize = 48,
         .usage = GpuBufferUsage::indirect | GpuBufferUsage::computeWrite},
        error));
    assert(!resources->createGpuBuffer({.data = computeInputData,
                                        .byteSize = 16,
                                        .usage = GpuBufferUsage::indirect},
                                       error));
    assert(error.find("Indirect command") != std::string::npos);
    assert(!resources->createGpuBuffer(
        {.data = computeInputData,
         .byteSize = 16,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite},
        error));
    assert(error.find("Compute-write") != std::string::npos);
    assert(!resources->createGpuBuffer(
        {.byteSize = 4,
         .elementStride = 4,
         .usage = GpuBufferUsage::index32 | GpuBufferUsage::indirect |
                  GpuBufferUsage::computeWrite | GpuBufferUsage::cpuUpdate},
        error));
    assert(error.find("Indirect draw-count") != std::string::npos);
    assert(resources->gpuBufferBytes() == 112 + 16 + 8 + 64 + 4);

    assert(resources->destroyGpuBuffer(dynamicVertex));
    assert(!resources->destroyGpuBuffer(dynamicVertex));
    assert(resources->gpuBufferBytes() == 112 + 16 + 8 + 64 + 4 - 32);
    assert(resources->destroyGpuBuffer(computeInput));
    assert(resources->destroyGpuBuffer(computeOutput));
    assert(resources->destroyGpuBuffer(indexBuffer));
    assert(resources->destroyGpuBuffer(dynamicIndex));
    assert(resources->destroyGpuBuffer(indirectBuffer));
    assert(resources->destroyGpuBuffer(indirectCount));
    assert(resources->gpuBufferBytes() == 0);
  }

  {
    auto *lookup = dynamic_cast<BgfxResourceLookup *>(resources.get());
    assert(lookup != nullptr);
    assert(!resources->createComputeProgram({}, error));
    assert(error.find("compute") != std::string::npos);
    const std::array<std::byte, 10> noopComputeShader{
        std::byte{'C'}, std::byte{'S'}, std::byte{'H'}, std::byte{5},
        std::byte{0},   std::byte{0},   std::byte{0},   std::byte{0},
        std::byte{0},   std::byte{0}};
    const auto custom = resources->createComputeProgram(
        {.shader = noopComputeShader, .debugName = "custom compute"}, error);
    assert(custom);
    assert(lookup->bgfxProgramIsCompute(custom));
    assert(resources->destroy(custom));
    assert(!lookup->bgfxProgramIsCompute(custom));
    for (const auto builtin : {BuiltinComputeProgram::InstanceClear,
                               BuiltinComputeProgram::InstanceCull,
                               BuiltinComputeProgram::InstanceIndirect}) {
      const auto program =
          resources->createBuiltinComputeProgram(builtin, error);
      assert(program);
      assert(lookup->bgfxProgramIsCompute(program));
      assert(resources->destroy(program));
    }
    const auto graphics =
        resources->createBuiltinProgram(BuiltinProgram::VertexColor3D, error);
    assert(graphics);
    assert(!lookup->bgfxProgramIsCompute(graphics));
    assert(resources->destroy(graphics));
  }

  const SamplerHandle sampler = resources->createSampler("s_test", error);
  assert(sampler);

  const std::array<std::byte, 6> indices{};
  const BufferHandle indexBuffer =
      resources->createBuffer(BufferCreateInfo{.kind = BufferKind::Index16,
                                               .data = indices,
                                               .debugName = "test indices"},
                              error);
  assert(indexBuffer);

  struct Vertex {
    float x;
    float y;
    float z;
    std::uint32_t color;
  };
  const std::array<Vertex, 3> vertices{};
  const auto vertexBytes =
      std::as_bytes(std::span<const Vertex>(vertices.data(), vertices.size()));
  const BufferHandle vertexBuffer = resources->createBuffer(
      BufferCreateInfo{
          .kind = BufferKind::Vertex,
          .data = vertexBytes,
          .vertexLayout =
              VertexLayout{.attributes =
                               {
                                   {.semantic = VertexSemantic::Position,
                                    .components = 3,
                                    .type = VertexElementType::Float},
                                   {.semantic = VertexSemantic::Color0,
                                    .components = 4,
                                    .type = VertexElementType::UInt8,
                                    .normalized = true},
                               }},
          .debugName = "test vertices"},
      error);
  assert(vertexBuffer);
  const BufferHandle dynamicVertexBuffer = resources->createBuffer(
      BufferCreateInfo{
          .kind = BufferKind::DynamicVertex,
          .data = vertexBytes,
          .vertexLayout =
              VertexLayout{.attributes =
                               {
                                   {.semantic = VertexSemantic::Position,
                                    .components = 3,
                                    .type = VertexElementType::Float},
                                   {.semantic = VertexSemantic::Color0,
                                    .components = 4,
                                    .type = VertexElementType::UInt8,
                                    .normalized = true},
                               }},
          .debugName = "dynamic test vertices"},
      error);
  assert(dynamicVertexBuffer);
  assert(resources->updateBuffer(dynamicVertexBuffer, vertexBytes, error));

  const BufferHandle invalidVertexBuffer =
      resources->createBuffer(BufferCreateInfo{.kind = BufferKind::Vertex,
                                               .data = vertexBytes,
                                               .vertexLayout = {},
                                               .debugName = "invalid vertices"},
                              error);
  assert(!invalidVertexBuffer);
  assert(error.find("attribute") != std::string::npos);

  const BufferHandle duplicateSemanticBuffer = resources->createBuffer(
      BufferCreateInfo{
          .kind = BufferKind::Vertex,
          .data = vertexBytes,
          .vertexLayout =
              VertexLayout{.attributes =
                               {
                                   {.semantic = VertexSemantic::Position,
                                    .components = 3},
                                   {.semantic = VertexSemantic::Position,
                                    .components = 1},
                               }},
          .debugName = "duplicate semantics"},
      error);
  assert(!duplicateSemanticBuffer);
  assert(error.find("duplicate") != std::string::npos);

  const RenderTargetHandles target = resources->createRenderTarget(
      RenderTargetCreateInfo{
          .width = 16, .height = 16, .debugName = "test target"},
      error);
  assert(target.frameBuffer);
  assert(target.color);
  assert(target.depth);
  assert(target.msaaSamples == 1);
  for (int samples : {0, 1, 2, 4, 8, 16}) {
    const auto multisample =
        resources->createRenderTarget({.width = 32,
                                       .height = 32,
                                       .debugName = "MSAA target",
                                       .msaaSamples = samples},
                                      error);
    assert(multisample.frameBuffer && multisample.color && multisample.depth);
    assert(multisample.msaaSamples == 1 || multisample.msaaSamples == samples);
    assert(resources->destroy(multisample.frameBuffer));
    assert(resources->destroy(multisample.color));
    assert(resources->destroy(multisample.depth));
  }
  assert(!resources->createRenderTarget({.msaaSamples = 3}, error).frameBuffer);
  assert(
      !resources->createRenderTarget({.msaaSamples = -1}, error).frameBuffer);
  assert(!resources->createTexture({.msaaSamples = 4}, error));
  const auto colorOnly = resources->createRenderTarget(
      {.width = 16, .height = 16, .depth = false, .msaaSamples = 4}, error);
  assert(colorOnly.frameBuffer && colorOnly.color && !colorOnly.depth);
  assert(resources->destroy(colorOnly.frameBuffer));
  assert(resources->destroy(colorOnly.color));

  assert(resources->destroy(indexBuffer));
  assert(!resources->destroy(indexBuffer));
  assert(resources->destroy(vertexBuffer));
  assert(resources->destroy(dynamicVertexBuffer));
  assert(resources->destroy(target.frameBuffer));
  assert(resources->destroy(target.depth));
  assert(resources->destroy(target.color));
  assert(resources->destroy(sampler));
  assert(resources->destroy(texture));

  {
    auto *lookup = dynamic_cast<BgfxResourceLookup *>(resources.get());
    assert(lookup != nullptr);
    const auto clearedBuffer = resources->createGpuBuffer(
        {.byteSize = 32,
         .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite},
        error);
    assert(clearedBuffer);
    assert(resources->gpuBufferBytes() == 32);
    resources->clear();
    assert(resources->gpuBufferBytes() == 0);
    assert(!lookup->bgfxGpuBuffer(clearedBuffer));
  }
  graphics.shutdown();
  return 0;
}
