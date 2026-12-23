#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/bgfx3d/PostProcessRenderer3D.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>
#include <string>

using namespace demi::runtime;
using namespace demi::runtime::render;

namespace {
using Pixel = std::array<std::uint8_t, 4>;
constexpr std::array<Pixel, 8> sourcePixels{{{0, 0, 0, 255},
                                             {32, 32, 32, 255},
                                             {128, 128, 128, 255},
                                             {255, 255, 255, 255},
                                             {100, 150, 200, 255},
                                             {210, 190, 170, 255},
                                             {200, 70, 20, 255},
                                             {20, 160, 50, 255}}};
// Reference ACES fitted values after +0.5 EV in linear light and sRGB encode.
constexpr std::array<Pixel, 8> gradedPixels{{{0, 0, 0, 255},
                                             {11, 11, 11, 255},
                                             {129, 129, 129, 255},
                                             {221, 221, 221, 255},
                                             {104, 154, 193, 255},
                                             {201, 189, 176, 255},
                                             {201, 57, 16, 255},
                                             {0, 163, 43, 255}}};

void expectPixels(const TextureReadback &image,
                  const std::array<Pixel, 8> &expected) {
  assert(image.width == expected.size() && image.height == 1);
  for (std::size_t pixel = 0; pixel < expected.size(); ++pixel) {
    for (std::size_t channel = 0; channel < 4; ++channel) {
      const auto actual =
          std::to_integer<int>(image.pixels[pixel * 4 + channel]);
      const auto wanted = int(expected[pixel][channel]);
      if (std::abs(actual - wanted) > 2) {
        std::cerr << "Pixel " << pixel << ", channel " << channel << ": got "
                  << actual << ", expected " << wanted << '\n';
        assert(false);
      }
    }
  }
}
} // namespace

int main() {
  BgfxGraphicsDevice graphics;
  std::string error;
  assert(graphics.initialize({.api = GraphicsApi::Vulkan,
                              .width = 64,
                              .height = 64,
                              .vsync = false,
                              .offscreen = true},
                             error));
  auto resources = createBgfxGpuResources();
  auto commands = createBgfxRenderCommands(*resources, {}, &error);
  assert(commands);
  PostProcessRenderer3D renderer(*resources, *commands);
  assert(renderer.initialize(error));
  const auto source =
      resources->createTexture({.width = 8,
                                .height = 1,
                                .data = std::as_bytes(std::span(sourcePixels)),
                                .filter = TextureFilter::Nearest},
                               error);
  assert(source);
  const auto target = resources->createRenderTarget(
      {.width = 8, .height = 1, .debugName = "post-process color regression"},
      error);
  assert(target.frameBuffer && target.color);
  const auto staging = resources->createTexture(
      {.width = 8, .height = 1, .blitDestination = true, .readback = true},
      error);
  assert(staging);

  const auto capture = [&](std::optional<PostProcessStackComponent> effect) {
    BgfxCameraFrame3D frame;
    frame.viewportWidth = 8;
    frame.viewportHeight = 1;
    frame.postProcess = effect;
    assert(renderer.present(frame, source, target.frameBuffer, error));
    assert(commands->copyTexture(3, target.color, staging, 8, 1, error));
    auto image = resources->readTexture(staging, error);
    assert(image);
    for (int frameIndex = 0;
         frameIndex < 32 && image->status == TextureReadbackStatus::Pending;
         ++frameIndex) {
      static_cast<void>(graphics.endFrame());
    }
    assert(image->status == TextureReadbackStatus::Ready);
    return image;
  };

  // MSAA/scaling presentation must preserve already-rendered display colors.
  expectPixels(*capture(std::nullopt), sourcePixels);
  expectPixels(*capture(PostProcessStackComponent{}), sourcePixels);
  // Exercise the real compiled fragment shader, including white/gray neutrality
  // and colored sky/foliage swatches, rather than duplicating it in a CPU test.
  expectPixels(*capture(PostProcessStackComponent{.exposure = 0.5F}),
               gradedPixels);
  // Color effects from a preceding camera must not leak into a neutral resolve.
  expectPixels(*capture(std::nullopt), sourcePixels);

  renderer.shutdown();
  assert(resources->destroy(staging));
  assert(resources->destroy(target.frameBuffer));
  assert(resources->destroy(target.depth));
  assert(resources->destroy(target.color));
  assert(resources->destroy(source));
  std::cout
      << "PASS: Vulkan post-process neutral resolve and ACES color output\n";
}
