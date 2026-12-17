#include "demi/runtime/render/CameraObservation2D.h"

#include "demi/runtime/render/BgfxRenderer2D.h"
#include "demi/runtime/render/backend/BgfxFrameSerial.h"
#include "demi/runtime/render/backend/GpuResources.h"
#include "demi/runtime/render/backend/RenderCommands.h"
#include "demi/runtime/scene/Transform2DHierarchy.h"
#include "demi/runtime/scene/WorldQueries.h"

#include <algorithm>
#include <cmath>

namespace demi::runtime::render {
struct CameraObservation2D::State {
  State(GpuResources &resources, RenderCommands &commands,
        BgfxRenderer2D &renderer)
      : resources(resources), commands(commands), renderer(renderer) {}
  ~State() { releaseTargets(); }

  void releaseTargets() {
    if (!bgfxSubmissionContextActive() ||
        contextSerial != bgfxContextSerial()) {
      return;
    }
    if (target.frameBuffer) {
      resources.destroy(target.frameBuffer);
    }
    if (target.color) {
      resources.destroy(target.color);
    }
    if (staging) {
      resources.destroy(staging);
    }
    target = {};
    staging = {};
  }

  GpuResources &resources;
  RenderCommands &commands;
  BgfxRenderer2D &renderer;
  CameraObservation2DConfig config;
  RenderTargetHandles target;
  TextureHandle staging;
  std::shared_ptr<TextureReadback> readback;
  std::uint64_t contextSerial = 0;
  std::uint64_t fixedTick = 0;
};

CameraObservation2D::CameraObservation2D(GpuResources &resources,
                                         RenderCommands &commands,
                                         BgfxRenderer2D &renderer)
    : state_(std::make_unique<State>(resources, commands, renderer)) {}
CameraObservation2D::~CameraObservation2D() = default;

bool CameraObservation2D::initialize(CameraObservation2DConfig config,
                                     std::string &error) {
  error.clear();
  const auto limits = state_->resources.limits();
  if (state_->readback) {
    error = "Camera observation is busy with an unconsumed capture.";
    return false;
  }
  if (!bgfxSubmissionContextActive() || !limits.supportsTextureReadback ||
      !limits.supportsTextureBlit || config.width == 0 || config.height == 0 ||
      config.width > limits.maxTextureSize ||
      config.height > limits.maxTextureSize ||
      std::uint32_t(config.firstView) + 1 >= limits.maxViews) {
    error = "Camera observation requires a real GPU with readback/blit support "
            "and valid dimensions/views.";
    return false;
  }
  auto target =
      state_->resources.createRenderTarget({.width = config.width,
                                            .height = config.height,
                                            .depth = false,
                                            .debugName = "camera-observation",
                                            .filter = TextureFilter::Nearest},
                                           error);
  if (!target.frameBuffer) {
    return false;
  }
  TextureCreateInfo stagingInfo;
  stagingInfo.width = config.width;
  stagingInfo.height = config.height;
  stagingInfo.format = TextureFormat::RGBA8;
  stagingInfo.filter = TextureFilter::Nearest;
  stagingInfo.debugName = "camera-observation.readback";
  stagingInfo.blitDestination = true;
  stagingInfo.readback = true;
  const auto staging = state_->resources.createTexture(stagingInfo, error);
  if (!staging) {
    state_->resources.destroy(target.frameBuffer);
    state_->resources.destroy(target.color);
    return false;
  }
  state_->releaseTargets();
  state_->config = config;
  state_->target = target;
  state_->staging = staging;
  state_->contextSerial = bgfxContextSerial();
  return true;
}

bool CameraObservation2D::request(const World &world,
                                  const Camera2DComponent &camera,
                                  Vec2 position, std::uint64_t fixedTick,
                                  std::string &error,
                                  float elapsedSimulationSeconds) {
  error.clear();
  if (!std::isfinite(elapsedSimulationSeconds) ||
      elapsedSimulationSeconds < 0.0F) {
    error = "Camera observation elapsed simulation time must be finite and "
            "nonnegative.";
    return false;
  }
  if (state_->readback) {
    error = "Camera observation is busy with an unconsumed capture.";
    return false;
  }
  if (!state_->target.frameBuffer || !bgfxSubmissionContextActive() ||
      state_->contextSerial != bgfxContextSerial()) {
    error = "Camera observation has no live initialized GPU context.";
    return false;
  }
  const auto &config = state_->config;
  if (!state_->renderer.beginFrameRegion(
          camera, position, config.firstView, 0, 0, config.width, config.height,
          elapsedSimulationSeconds, error, 1.0F, state_->target.frameBuffer)) {
    return false;
  }
  const bool drawn = state_->renderer.drawWorld(
      world, false, {.debugOverlays = false, .respectFog = config.respectFog});
  const bool closed = state_->renderer.endFrame(error);
  if (!drawn || !closed) {
    if (error.empty()) {
      error = "Camera observation world rendering failed.";
    }
    return false;
  }
  if (!state_->commands.copyTexture(config.firstView + 1, state_->target.color,
                                    state_->staging, config.width,
                                    config.height, error)) {
    return false;
  }
  state_->readback = state_->resources.readTexture(state_->staging, error);
  if (!state_->readback) {
    return false;
  }
  state_->fixedTick = fixedTick;
  return true;
}

bool CameraObservation2D::request(const World &world,
                                  std::string_view cameraEntityId,
                                  std::uint64_t fixedTick, std::string &error,
                                  float elapsedSimulationSeconds) {
  const auto *entity = findEntity(world, std::string(cameraEntityId));
  const auto *camera =
      entity ? entity->component<Camera2DComponent>() : nullptr;
  const auto transform =
      entity ? resolveWorldTransform2D(world, *entity) : std::nullopt;
  if (!entity || !entity->enabled || !camera || !transform) {
    error = "Camera observation requires an enabled camera with a resolved 2D "
            "transform.";
    return false;
  }
  return request(world, *camera, transform->position, fixedTick, error,
                 elapsedSimulationSeconds);
}

bool CameraObservation2D::pending() const { return bool(state_->readback); }

std::optional<CameraObservationImage2D>
CameraObservation2D::take(std::string &error) {
  error.clear();
  if (!state_->readback) {
    return std::nullopt;
  }
  const auto &readback = *state_->readback;
  if (readback.status == TextureReadbackStatus::Cancelled ||
      !bgfxSubmissionContextActive() ||
      readback.contextSerial != bgfxContextSerial()) {
    state_->readback.reset();
    error = "Camera observation GPU context was retired.";
    return std::nullopt;
  }
  if (readback.status == TextureReadbackStatus::Pending) {
    return std::nullopt;
  }
  CameraObservationImage2D image{
      readback.width, readback.height, state_->fixedTick, {}};
  image.rgb.resize(std::size_t(image.width) * image.height * 3);
  const bool flip = state_->resources.limits().originBottomLeft;
  for (std::size_t row = 0; row < image.height; ++row) {
    const auto sourceRow = flip ? image.height - 1 - row : row;
    for (std::size_t column = 0; column < image.width; ++column) {
      const auto source = 4 * (sourceRow * image.width + column);
      const auto destination = 3 * (row * image.width + column);
      for (std::size_t channel = 0; channel < 3; ++channel) {
        image.rgb[destination + channel] =
            std::to_integer<std::uint8_t>(readback.pixels[source + channel]);
      }
    }
  }
  state_->readback.reset();
  return image;
}

} // namespace demi::runtime::render
