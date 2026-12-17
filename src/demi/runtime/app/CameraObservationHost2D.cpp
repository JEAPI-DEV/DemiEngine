#include "demi/runtime/app/CameraObservationHost2D.h"

#include "demi/runtime/assets/RegistryAssetResourceLoader.h"
#include "demi/runtime/render/BgfxRenderer2D.h"
#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/backend/GpuResources.h"
#include "demi/runtime/render/backend/RenderCommands.h"

#include <chrono>
#include <thread>

namespace demi::runtime::render {
struct CameraObservationHost2D::State {
  ~State() {
    observation.reset();
    if (renderer) {
      renderer->shutdown();
    }
    renderer.reset();
    commands.reset();
    resources.reset();
    device.shutdown();
  }

  bool reloadAssets(const AssetRegistry &registry, std::string &error) {
    auto candidate = std::make_unique<BgfxRenderer2D>(*resources, *commands);
    if (!candidate->initialize(error)) {
      return false;
    }
    std::vector<std::string> diagnostics;
    if (!candidate->loadAssets(registry, diagnostics)) {
      error = diagnostics.empty() ? "Camera observation assets failed to load."
                                  : diagnostics.front();
      return false;
    }
    auto capture = std::make_unique<CameraObservation2D>(*resources, *commands,
                                                         *candidate);
    if (!capture->initialize(config, error)) {
      return false;
    }
    observation = std::move(capture);
    renderer = std::move(candidate);
    return true;
  }

  std::optional<CameraObservationImage2D> wait(std::string &error) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
      static_cast<void>(device.endFrame());
      auto image = observation->take(error);
      if (image || !error.empty()) {
        return image;
      }
      std::this_thread::yield();
    }
    error = "Camera observation GPU readback timed out.";
    return std::nullopt;
  }

  CameraObservation2DConfig config;
  BgfxGraphicsDevice device;
  std::unique_ptr<GpuResources> resources;
  std::unique_ptr<RenderCommands> commands;
  std::unique_ptr<BgfxRenderer2D> renderer;
  std::unique_ptr<CameraObservation2D> observation;
};

CameraObservationHost2D::CameraObservationHost2D()
    : state_(std::make_unique<State>()) {}
CameraObservationHost2D::~CameraObservationHost2D() = default;

bool CameraObservationHost2D::initialize(CameraObservation2DConfig config,
                                         std::string &error) {
  if (state_->resources) {
    error = "Camera observation host is already initialized.";
    return false;
  }
  if (!state_->device.initialize({.api = GraphicsApi::Vulkan,
                                  .width = config.width,
                                  .height = config.height,
                                  .vsync = false,
                                  .offscreen = true},
                                 error)) {
    return false;
  }
  state_->config = config;
  state_->resources = createBgfxGpuResources();
  state_->commands = createBgfxRenderCommands(*state_->resources, {}, &error);
  return state_->commands && state_->reloadAssets({}, error);
}

void CameraObservationHost2D::resetVisualSimulation() {
  if (state_->renderer) {
    state_->renderer->resetVisualSimulation();
  }
}

EmbeddedRuntimeHostServices CameraObservationHost2D::hostServices() {
  return {.createAssetLoader = [this](const AssetRegistry &registry,
                                      std::string &error)
              -> std::shared_ptr<assets::AssetResourceLoader> {
    if (!state_->resources) {
      error = "Camera observation host is not initialized.";
      return {};
    }
    return std::make_shared<RegistryAssetResourceLoader>(
        registry,
        RegistryAssetBackend{
            .name = "bgfx-offscreen-2d",
            .assetTypes = {"Font2D", "GifAnimation2D", "Icon2D",
                           "ImageAnimation2D", "Material", "RenderTarget",
                           "Shader", "SvgTexture2D", "Texture2D", "Tilemap2D"},
            .apply = [this](const AssetRegistry &assets, std::string &failure) {
              return state_->reloadAssets(assets, failure);
            }});
  }};
}

std::optional<CameraObservationImage2D>
CameraObservationHost2D::capture(const World &world,
                                 std::string_view cameraEntityId,
                                 std::uint64_t fixedTick, std::string &error,
                                 float elapsedSimulationSeconds) {
  if (!state_->observation ||
      !state_->observation->request(world, cameraEntityId, fixedTick, error,
                                    elapsedSimulationSeconds)) {
    if (error.empty()) {
      error = "Camera observation host is not initialized.";
    }
    return std::nullopt;
  }
  return state_->wait(error);
}

std::optional<CameraObservationImage2D>
CameraObservationHost2D::capture(const World &world,
                                 const Camera2DComponent &camera, Vec2 position,
                                 std::uint64_t fixedTick, std::string &error,
                                 float elapsedSimulationSeconds) {
  if (!state_->observation ||
      !state_->observation->request(world, camera, position, fixedTick, error,
                                    elapsedSimulationSeconds)) {
    if (error.empty()) {
      error = "Camera observation host is not initialized.";
    }
    return std::nullopt;
  }
  return state_->wait(error);
}
} // namespace demi::runtime::render
