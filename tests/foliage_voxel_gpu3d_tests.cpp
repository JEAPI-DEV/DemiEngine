#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/bgfx3d/FoliageBrickBindings3D.h"
#include "demi/runtime/render/bgfx3d/GpuInstanceCompaction3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include "demi/runtime/render/bgfx3d/PrimitiveMeshFactory3D.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>

using namespace demi::runtime;
using namespace demi::runtime::render;

enum class CaptureMode {
  Volume,
  Dither,
  Flat,
  Occluded,
  Instanced,
  Mrt,
  Perspective,
  AtlasRectangle,
  GpuInstanced,
  GpuMrt,
  EntryNormal,
  EntryNormalOblique,
  NearClipped,
  FarClipped,
  InsideBox,
  Mirrored,
  PerspectiveNearClipped,
  PerspectiveFarClipped,
  TranslatedNearClipped,
  TranslatedFarClipped
};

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
  const auto program =
      resources->createBuiltinProgram(BuiltinProgram::FoliageVoxel3D, error);
  const auto instancedProgram = resources->createBuiltinProgram(
      BuiltinProgram::FoliageVoxel3DInstanced, error);
  const auto depthProgram = resources->createBuiltinProgram(
      BuiltinProgram::FoliageVoxel3DInstanced, true, error);
  const auto flatProgram =
      resources->createBuiltinProgram(BuiltinProgram::VertexColor3D, error);
  const auto sampler = resources->createSampler("s_texColor", error);
  const auto grid =
      resources->createUniform("u_foliageGrid", UniformType::Vec4, 1, error);
  const auto ray =
      resources->createUniform("u_foliageRay", UniformType::Vec4, 1, error);
  const auto atlasUniform =
      resources->createUniform("u_foliageAtlas", UniformType::Vec4, 1, error);
  assert(program && flatProgram && sampler && grid && ray);
  FoliageVoxelVolume3D volume;
  volume.bounds = {{0, 0, 0}, {2, 2, 2}};
  volume.cellSize = 1;
  volume.dimensions = {2, 2, 2};
  // Empty front slab, occupied back slab, with a genuine hole in its top right.
  volume.cells = {0, 0, 0, 0, 0xff00ff00U, 0xff00ff00U, 0xff00ff00U, 0};
  FoliageBrickAtlas3D atlas(*resources);
  FoliageVoxelBrick3D brick(atlas);
  assert(brick.upload(volume, error));
  auto redVolume = volume;
  for (auto &cell : redVolume.cells) {
    if (cell != 0) {
      cell = 0xff0000ffU;
    }
  }
  FoliageVoxelBrick3D redBrick(atlas);
  assert(redBrick.upload(redVolume, error));
  assert(redBrick.texture == brick.texture);
  assert(redBrick.atlasCoordinates != brick.atlasCoordinates);
  auto solidVolume = volume;
  solidVolume.cells.assign(8, 0xff00ff00U);
  FoliageVoxelBrick3D entryBrick(atlas);
  assert(entryBrick.upload(solidVolume, error));
  {
    FoliageBrickAtlas3D temporary(*resources);
    {
      FoliageVoxelBrick3D retained(temporary);
      assert(retained.upload(volume, error));
      temporary.clear();
      assert(temporary.residentBytes() > 0);
    }
    assert(temporary.residentBytes() == 0);
    temporary.setMaximumBytes(0);
    FoliageVoxelBrick3D denied(temporary);
    assert(!denied.upload(volume, error));
    assert(!error.empty());
    error.clear();
  }
  std::vector<std::unique_ptr<FoliageVoxelBrick3D>> sharedBricks;
  for (unsigned i = 0; i < 512; ++i) {
    auto sample = std::make_unique<FoliageVoxelBrick3D>(atlas);
    assert(sample->upload(volume, error));
    assert(sample->texture == brick.texture);
    sharedBricks.push_back(std::move(sample));
  }

  // Bounded atlas pages recycle released rectangles instead of growing.
  {
    FoliageBrickAtlas3D bounded(*resources);
    const unsigned pageHeight =
        std::min(4096U, unsigned(resources->limits().maxTextureSize));
    const std::size_t pageBytes = std::size_t(1024) * pageHeight * 4;
    bounded.setMaximumBytes(pageBytes);
    FoliageVoxelVolume3D dense;
    dense.bounds = {{0, 0, 0}, {32, 32, 32}};
    dense.cellSize = 1;
    dense.dimensions = {32, 32, 32};
    dense.cells.assign(32 * 32 * 32, 0xff00ff00U);
    std::vector<std::unique_ptr<FoliageVoxelBrick3D>> bricks;
    const unsigned perPage = (1024 / 32) * (pageHeight / (32 * 32));
    for (unsigned i = 0; i < perPage; ++i) {
      auto tile = std::make_unique<FoliageVoxelBrick3D>(bounded);
      assert(tile->upload(dense, error));
      bricks.push_back(std::move(tile));
    }
    assert(bounded.residentBytes() == pageBytes);
    {
      FoliageVoxelBrick3D overflow(bounded);
      assert(!overflow.upload(dense, error));
      assert(!error.empty());
      error.clear();
    }
    bricks.pop_back();
    FoliageVoxelBrick3D reused(bounded);
    assert(reused.upload(dense, error));
    assert(bounded.residentBytes() == pageBytes);
  }

  PrimitiveMeshData3D cube;
  assert(createPrimitiveMesh3D("cube", cube));
  GpuMesh3D bounds(*resources);
  assert(bounds.upload(cube.positions, cube.textureCoordinates, cube.indices,
                       0xffffffffU, error));
  GpuMesh3D occluder(*resources);
  const std::array<Vec3, 4> quad{
      {{-1, -1, 10.5F}, {1, -1, 10.5F}, {1, 1, 10.5F}, {-1, 1, 10.5F}}};
  const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
  assert(occluder.upload(quad, {}, indices, 0xff0000ffU, error));
  const auto target =
      resources->createRenderTarget({.width = 32, .height = 32}, error);
  const auto staging = resources->createTexture(
      {.width = 32, .height = 32, .blitDestination = true, .readback = true},
      error);
  assert(target.frameBuffer && staging);
  const auto linearDepth =
      resources->createTexture({.width = 32,
                                .height = 32,
                                .format = TextureFormat::RGBA8,
                                .renderTarget = true},
                               error);
  const auto depthStaging =
      resources->createTexture({.width = 32,
                                .height = 32,
                                .format = TextureFormat::RGBA8,
                                .blitDestination = true,
                                .readback = true},
                               error);
  const std::array attachments{target.color, linearDepth, target.depth};
  const auto mrt = resources->createFrameBuffer(
      attachments, "Voxel analytic depth regression", error);
  assert(linearDepth && depthStaging && mrt);
  std::shared_ptr<TextureReadback> capturedDepth;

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
  values[7] = {0, .8F, 1, 0}; // Unlit isolates the source voxel's actual RGB.
  std::array<DrawUniformValue, 10> uniforms;
  for (std::size_t i = 0; i < names.size(); ++i) {
    handles[i] =
        resources->createUniform(names[i], UniformType::Vec4, 1, error);
    uniforms[i] = {.handle = handles[i], .values = values[i]};
  }
  auto ditherValues = values;
  ditherValues[1] = {0.0F, -0.5F, 1.0F, 0.0F};
  auto ditherUniforms = uniforms;
  ditherUniforms[1].values = ditherValues[1];
  BgfxCameraFrame3D frame;
  frame.viewportWidth = frame.viewportHeight = 32;
  frame.camera.perspective = false;
  frame.camera.orthographicSize = 4;
  const auto transform =
      composeMeshTransform3D({{0, 0, 11}, {}, {2, 2, 2}}, {1, 1, 1});
  const DrawState state{
      .depthTest = DepthTest::Less, .cull = CullMode::None, .writeDepth = true};
  GpuInstanceCompaction3D compaction(*resources);
  const auto capture = [&](CaptureMode mode) {
    const bool analyticDepth =
        mode == CaptureMode::Mrt || mode == CaptureMode::GpuMrt;
    std::unique_ptr<GpuInstanceStream3D> stream;
    auto captureFrame = frame;
    const bool entryNormal = mode == CaptureMode::EntryNormal ||
                             mode == CaptureMode::EntryNormalOblique;
    const bool nearClipped = mode == CaptureMode::NearClipped ||
                             mode == CaptureMode::PerspectiveNearClipped ||
                             mode == CaptureMode::TranslatedNearClipped;
    const bool farClipped = mode == CaptureMode::FarClipped ||
                            mode == CaptureMode::PerspectiveFarClipped ||
                            mode == CaptureMode::TranslatedFarClipped;
    const bool translated = mode == CaptureMode::TranslatedNearClipped ||
                            mode == CaptureMode::TranslatedFarClipped;
    captureFrame.camera.perspective =
        mode == CaptureMode::Perspective || entryNormal ||
        mode == CaptureMode::InsideBox ||
        mode == CaptureMode::PerspectiveNearClipped ||
        mode == CaptureMode::PerspectiveFarClipped;
    if (translated) {
      captureFrame.position = {10000, 500, 20000};
    }
    if (mode == CaptureMode::InsideBox) {
      captureFrame.position = {0, 0, 10.5F};
    }
    if (mode == CaptureMode::EntryNormalOblique) {
      captureFrame.position = {3, 0, 0};
      const float length = std::sqrt(130.F);
      captureFrame.forward = {-3 / length, 0, 11 / length};
    }
    FoliageBrickBindings3D bindings(*commands, grid, ray, atlasUniform,
                                    captureFrame);
    bindings.bind(
        entryNormal ? entryBrick
                    : (mode == CaptureMode::AtlasRectangle ? redBrick : brick));
    assert(commands->configureView3D(
        {.id = 0,
         .width = 32,
         .height = 32,
         .clearRgba = 0x0000ffffU,
         .eye = {captureFrame.position.x, captureFrame.position.y,
                 captureFrame.position.z},
         .forward = {captureFrame.forward.x, captureFrame.forward.y,
                     captureFrame.forward.z},
         .nearClip = nearClipped ? 10.5F : .1F,
         .farClip = farClipped ? 11.5F : 100.F,
         .orthographicSize = 4,
         .perspective = captureFrame.camera.perspective,
         .frameBuffer = analyticDepth ? mrt : target.frameBuffer,
         .sequential = true},
        error));
    auto activeUniforms =
        mode == CaptureMode::Dither ? ditherUniforms : uniforms;
    const std::array<float, 4> normalDebug{1, 0, 0, 0};
    const std::array<float, 4> viewPosition{captureFrame.position.x,
                                            captureFrame.position.y,
                                            captureFrame.position.z, .01F};
    if (entryNormal) {
      activeUniforms[2].values = normalDebug;
    }
    activeUniforms[6].values = viewPosition;
    if (mode == CaptureMode::GpuInstanced || mode == CaptureMode::GpuMrt) {
      stream = std::make_unique<GpuInstanceStream3D>(*resources);
      const std::array<GpuInstanceRecord3D, 2> records{
          {{transform, {0, 0, 11, std::sqrt(3.F)}},
           {composeMeshTransform3D({{1, 1, 11}, {}, {2, 2, 2}}, {1, 1, 1}),
            {1, 1, 11, std::sqrt(3.F)}}}};
      assert(stream->initialize(records, error));
      const std::array<std::uint32_t, 4> selected{1, 0, 0, 0};
      assert(stream->setSelection(selected, error));
      assert(compaction.dispatch(*commands, *stream, captureFrame, {}, 0, 0,
                                 bounds.indexCount(), 0, error));
      assert(bounds.drawGpuInstanced(
          bindings, 0, analyticDepth ? depthProgram : instancedProgram,
          brick.texture, sampler, stream->instances(), stream->indirect(),
          state, error, activeUniforms));
    } else if (mode == CaptureMode::Instanced || mode == CaptureMode::Mrt) {
      const std::array matrices{
          transform,
          composeMeshTransform3D({{1000, 0, 11}, {}, {2, 2, 2}}, {1, 1, 1})};
      assert(bounds.drawInstanced(
          bindings, 0,
          mode == CaptureMode::Mrt ? depthProgram : instancedProgram,
          brick.texture, sampler, matrices, state, error, activeUniforms));
    } else if (mode != CaptureMode::Flat) {
      auto drawTransform = transform;
      if (translated) {
        drawTransform = composeMeshTransform3D(
            {{10000, 500, 20011}, {}, {2, 2, 2}}, {1, 1, 1});
      } else if (mode == CaptureMode::Mirrored) {
        drawTransform =
            composeMeshTransform3D({{0, 0, 11}, {}, {-2, 2, 2}}, {1, 1, 1});
      }
      assert(bounds.draw(bindings, 0, program, brick.texture, sampler,
                         drawTransform, state, error, activeUniforms));
    }
    if (mode == CaptureMode::Occluded || mode == CaptureMode::Flat) {
      assert(occluder.draw(*commands, 0, flatProgram, {}, {},
                           composeMeshTransform3D({}, {1, 1, 1}), state,
                           error));
    }
    if (analyticDepth) {
      assert(
          commands->copyTexture(2, linearDepth, depthStaging, 32, 32, error));
      capturedDepth = resources->readTexture(depthStaging, error);
      assert(capturedDepth);
    }
    assert(commands->copyTexture(1, target.color, staging, 32, 32, error));
    auto image = resources->readTexture(staging, error);
    assert(image);
    for (unsigned i = 0;
         i < 32 && image->status == TextureReadbackStatus::Pending; ++i) {
      static_cast<void>(device.endFrame());
    }
    assert(image->status == TextureReadbackStatus::Ready);
    return image;
  };
  const auto colorAt = [](const TextureReadback &image, unsigned x,
                          unsigned y) {
    const auto offset = (y * image.width + x) * 4;
    return std::array<unsigned, 3>{
        std::to_integer<unsigned>(image.pixels[offset]),
        std::to_integer<unsigned>(image.pixels[offset + 1]),
        std::to_integer<unsigned>(image.pixels[offset + 2])};
  };
  const auto image = capture(CaptureMode::Volume);
  const auto green = colorAt(*image, 12, 20);
  assert(green[0] < 3 && green[1] > 252 && green[2] < 3);
  const auto greenPixels = [&](const TextureReadback &captured) {
    unsigned count = 0;
    for (unsigned y = 0; y < captured.height; ++y) {
      for (unsigned x = 0; x < captured.width; ++x) {
        const auto pixel = colorAt(captured, x, y);
        if (pixel[0] < 3 && pixel[1] > 252 && pixel[2] < 3)
          ++count;
      }
    }
    return count;
  };
  const auto fullGreen = greenPixels(*image);
  const auto ditherImage = capture(CaptureMode::Dither);
  const auto ditherGreen = greenPixels(*ditherImage);
  assert(fullGreen > 0);
  assert(ditherGreen > fullGreen / 4 && ditherGreen < fullGreen * 3 / 4);
  unsigned holes = 0;
  for (const unsigned x : {12U, 20U}) {
    for (const unsigned y : {12U, 20U}) {
      const auto pixel = colorAt(*image, x, y);
      holes += pixel[0] < 3 && pixel[1] < 3 && pixel[2] > 252 ? 1U : 0U;
    }
  }
  assert(holes == 1);
  const auto flat = colorAt(*capture(CaptureMode::Flat), 12, 20);
  assert(flat[0] > 252 && flat[1] < 3 && flat[2] < 3);
  const auto covered = colorAt(*capture(CaptureMode::Occluded), 12, 20);
  // The occluder lies behind the empty bounds face and before the actual hit.
  // Writing bounds depth would wrongly hide it; voxel surface depth must win.
  assert(covered[0] > 252 && covered[1] < 3 && covered[2] < 3);
  const auto instanced = colorAt(*capture(CaptureMode::Instanced), 12, 20);
  assert(instanced[0] < 3 && instanced[1] > 252 && instanced[2] < 3);
  const auto gpuInstanced = capture(CaptureMode::GpuInstanced);
  assert(gpuInstanced->pixels == image->pixels);
  const auto analytic = colorAt(*capture(CaptureMode::Mrt), 12, 20);
  assert(analytic[0] < 3 && analytic[1] > 252 && analytic[2] < 3);
  for (unsigned i = 0;
       i < 32 && capturedDepth->status == TextureReadbackStatus::Pending; ++i) {
    static_cast<void>(device.endFrame());
  }
  assert(capturedDepth->status == TextureReadbackStatus::Ready);
  // Observe the analytic output through RGBA8 staging; the runtime uses R32F.
  const auto offset = (20 * 32 + 12) * 4;
  const auto depth =
      std::to_integer<unsigned>(capturedDepth->pixels[offset]) / 255.F;
  assert(std::abs(depth - .11F) < .005F);
  const auto gpuAnalytic = capture(CaptureMode::GpuMrt);
  assert(gpuAnalytic->pixels == image->pixels);
  for (unsigned attempt = 0;
       attempt < 32 && capturedDepth->status == TextureReadbackStatus::Pending;
       ++attempt) {
    static_cast<void>(device.endFrame());
  }
  assert(capturedDepth->status == TextureReadbackStatus::Ready);
  const auto gpuDepth =
      std::to_integer<unsigned>(capturedDepth->pixels[offset]) / 255.F;
  assert(std::abs(gpuDepth - depth) < .005F);
  const auto perspective = colorAt(*capture(CaptureMode::Perspective), 16, 16);
  assert(perspective[0] < 3 && perspective[1] > 252 && perspective[2] < 3);
  const auto alternate = colorAt(*capture(CaptureMode::AtlasRectangle), 12, 20);
  assert(alternate[0] > 252 && alternate[1] < 3 && alternate[2] < 3);
  // Entry/exit clipping must preserve the occupied slab between them. A
  // raster back-face cull alone loses the near-clipped view; front-face
  // culling loses the far-clipped view.
  assert(capture(CaptureMode::NearClipped)->pixels == image->pixels);
  assert(capture(CaptureMode::FarClipped)->pixels == image->pixels);
  assert(capture(CaptureMode::TranslatedNearClipped)->pixels == image->pixels);
  assert(capture(CaptureMode::TranslatedFarClipped)->pixels == image->pixels);
  const auto perspectiveReference = capture(CaptureMode::Perspective);
  assert(capture(CaptureMode::PerspectiveNearClipped)->pixels ==
         perspectiveReference->pixels);
  assert(capture(CaptureMode::PerspectiveFarClipped)->pixels ==
         perspectiveReference->pixels);
  const auto inside = capture(CaptureMode::InsideBox);
  assert(greenPixels(*inside) > fullGreen);
  const auto mirrored = capture(CaptureMode::Mirrored);
  for (unsigned y = 0; y < image->height; ++y) {
    for (unsigned x = 0; x < image->width; ++x) {
      assert(colorAt(*mirrored, x, y) ==
             colorAt(*image, image->width - x - 1, y));
    }
  }
  const auto entryNormal = colorAt(*capture(CaptureMode::EntryNormal), 16, 16);
  const auto movedEntryNormal =
      colorAt(*capture(CaptureMode::EntryNormalOblique), 16, 16);
  assert(entryNormal[0] >= 126 && entryNormal[0] <= 129);
  assert(entryNormal[2] < 3);
  assert(entryNormal == movedEntryNormal);
  assert(resources->destroy(mrt));
  assert(resources->destroy(linearDepth));
  assert(resources->destroy(depthStaging));
  assert(resources->destroy(instancedProgram));
  assert(resources->destroy(depthProgram));
  for (auto handle : handles) {
    assert(resources->destroy(handle));
  }
  for (auto handle : {grid, ray, atlasUniform}) {
    assert(resources->destroy(handle));
  }
  assert(resources->destroy(program));
  assert(resources->destroy(flatProgram));
  assert(resources->destroy(sampler));
  assert(resources->destroy(target.frameBuffer));
  assert(resources->destroy(target.depth));
  assert(resources->destroy(target.color));
  assert(resources->destroy(staging));
  std::cout
      << "PASS: Vulkan voxel color, empty cells and actual surface depth\n";
}
