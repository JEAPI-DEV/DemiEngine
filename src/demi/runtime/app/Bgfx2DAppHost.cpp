#include "demi/runtime/app/Bgfx2DAppHost.h"

#include "demi/runtime/assets/RegistryAssetResourceLoader.h"
#include "demi/runtime/render/BgfxRenderer2D.h"
#include "demi/runtime/render/CameraObservation2D.h"
#include "demi/runtime/render/backend/GpuResources.h"
#include "demi/runtime/render/backend/RenderCommands.h"

#include <utility>

namespace demi::runtime {

class Bgfx2DAppHost::RendererOwner {
public:
  RendererOwner(render::GpuResources &resources,
                render::RenderCommands &commands)
      : renderer(resources, commands),
        observation(resources, commands, renderer) {}
  ~RendererOwner() {
    if (operation &&
        operation->status == render::CameraObservationStatus2D::Pending) {
      operation->status = render::CameraObservationStatus2D::Failed;
      operation->error = "Camera observation host was reloaded or shut down.";
    }
  }

  void finishObservation() {
    if (!operation || !observation.pending()) {
      return;
    }
    std::string error;
    auto image = observation.take(error);
    if (operation->status != render::CameraObservationStatus2D::Pending) {
      return;
    }
    operation->error = std::move(error);
    if (image) {
      operation->image = std::move(image);
      operation->status = render::CameraObservationStatus2D::Ready;
    } else if (!operation->error.empty()) {
      operation->status = render::CameraObservationStatus2D::Failed;
    }
  }

  void submitObservation(const World &world, std::uint64_t submittedTick) {
    if (!operation ||
        operation->status != render::CameraObservationStatus2D::Pending ||
        observation.pending()) {
      return;
    }
    if ((width != configuredWidth || height != configuredHeight) &&
        !observation.initialize({.width = width, .height = height},
                                operation->error)) {
      operation->status = render::CameraObservationStatus2D::Failed;
      return;
    }
    configuredWidth = width;
    configuredHeight = height;
    if (!observation.request(world, cameraId, submittedTick,
                             operation->error)) {
      operation->status = render::CameraObservationStatus2D::Failed;
    }
  }

  render::BgfxRenderer2D renderer;
  render::CameraObservation2D observation;
  std::shared_ptr<render::CameraObservationOperation2D> operation;
  std::string cameraId;
  std::uint16_t width = 0;
  std::uint16_t height = 0;
  std::uint16_t configuredWidth = 0;
  std::uint16_t configuredHeight = 0;
};

Bgfx2DAppHost::Bgfx2DAppHost() = default;

Bgfx2DAppHost::~Bgfx2DAppHost() { shutdown(); }

bool Bgfx2DAppHost::initialize(const Bgfx2DAppHostConfig &config,
                               const AssetRegistry &assets,
                               std::vector<std::string> &diagnostics,
                               std::string &error) {
  if (renderer_ != nullptr) {
    error = "The bgfx 2D application host is already initialized.";
    return false;
  }
  if (!context_.initialize({.title = config.title,
                            .width = config.width,
                            .height = config.height,
                            .graphicsApi = config.graphicsApi,
                            .vsync = config.vsync,
                            .debugGraphics = config.debugGraphics,
                            .windowMode = config.windowMode},
                           error))
    return false;
  renderer_ = std::make_unique<RendererOwner>(*context_.resources(),
                                              *context_.commands());
  if (!renderer_->renderer.initialize(error)) {
    shutdown();
    return false;
  }
  static_cast<void>(renderer_->renderer.loadAssets(assets, diagnostics));
  return true;
}

bool Bgfx2DAppHost::reloadAssets(const AssetRegistry &assets,
                                 std::vector<std::string> &diagnostics,
                                 std::string &error) {
  if (renderer_ == nullptr) {
    error = "The bgfx 2D application host is not initialized.";
    return false;
  }
  auto candidate = std::make_unique<RendererOwner>(*context_.resources(),
                                                   *context_.commands());
  if (!candidate->renderer.initialize(error))
    return false;
  if (!candidate->renderer.loadAssets(assets, diagnostics)) {
    candidate->renderer.shutdown();
    error = "One or more 2D assets failed to load.";
    return false;
  }
  renderer_->renderer.shutdown();
  renderer_ = std::move(candidate);
  return true;
}

std::shared_ptr<assets::AssetResourceLoader>
Bgfx2DAppHost::createAssetLoader(const AssetRegistry &source) {
  return std::make_shared<RegistryAssetResourceLoader>(
      source,
      RegistryAssetBackend{
          .name = "bgfx-2d",
          .assetTypes = {"Font2D", "GifAnimation2D", "Icon2D",
                         "ImageAnimation2D", "Material", "RenderTarget",
                         "Shader", "SvgTexture2D", "Texture2D", "Tilemap2D"},
          .apply = [this](const AssetRegistry &assets, std::string &error) {
            std::vector<std::string> diagnostics;
            if (reloadAssets(assets, diagnostics, error))
              return true;
            if (error.empty() && !diagnostics.empty())
              error = diagnostics.front();
            return false;
          }});
}

void Bgfx2DAppHost::shutdown() {
  if (renderer_ != nullptr)
    renderer_->renderer.shutdown();
  renderer_.reset();
  context_.shutdown();
}

void Bgfx2DAppHost::poll(InputState &input) {
  context_.poll(input);
  if (renderer_) {
    renderer_->finishObservation();
  }
}

const platform::PlatformFrameState &Bgfx2DAppHost::frameState() const {
  return context_.frameState();
}

bool Bgfx2DAppHost::setWindowTitle(const std::string &title, std::string &error) {
  return context_.setWindowTitle(title, error);
}

bool Bgfx2DAppHost::setWindowMode(const std::string_view mode,
                                  std::string &error) {
  return context_.setWindowMode(mode, error);
}

bool Bgfx2DAppHost::setMouseCaptured(const bool captured, std::string &error) {
  return context_.setMouseCaptured(captured, error);
}
bool Bgfx2DAppHost::setMouseVisible(bool visible,std::string &error) {
  return context_.setMouseVisible(visible,error);
}

bool Bgfx2DAppHost::requestFrameRate(const float framesPerSecond) {
  return context_.requestFrameRate(framesPerSecond);
}

std::string Bgfx2DAppHost::clipboard() const { return context_.clipboard(); }

bool Bgfx2DAppHost::setClipboard(const std::string &text, std::string &error) {
  return context_.setClipboard(text, error);
}

bool Bgfx2DAppHost::requestPermission(const std::string &permission,
                                      std::function<void(bool, bool)> result,
                                      std::string &error) {
  return context_.requestPermission(permission, std::move(result), error);
}

bool Bgfx2DAppHost::renderFrame(const World &world,
                                const Camera2DComponent &camera,
                                const Vec2 cameraPosition,
                                const float deltaSeconds,
                                const navigation::NavigationGrid2D *navigation,
                                std::string &error,
                                const float physicsInterpolationAlpha) {
  if (renderer_ == nullptr) {
    error = "The bgfx 2D application host is not initialized.";
    return false;
  }
  if (!context_.beginFrame(error))
    return false;
  const bool began = renderer_->renderer.beginFrame(
      camera, cameraPosition, context_.viewportWidth(),
      context_.viewportHeight(), deltaSeconds, error,
      physicsInterpolationAlpha);
  if (!began) {
    context_.endFrame();
    return false;
  }

  bool rendered = renderer_->renderer.drawWorld(world);
  if (rendered && navigation != nullptr)
    rendered = renderer_->renderer.drawNavigation(*navigation);
  if (rendered)
    rendered = renderer_->renderer.drawHud(world);
  std::string flushError;
  const bool flushed = renderer_->renderer.endFrame(flushError);
  if (rendered && flushed) {
    renderer_->submitObservation(world, observationTick_);
  }
  context_.endFrame();
  renderer_->finishObservation();
  if (!rendered) {
    error = "A bgfx 2D draw command could not be queued.";
    return false;
  }
  if (!flushed) {
    error = std::move(flushError);
    return false;
  }
  return true;
}

std::shared_ptr<render::CameraObservationOperation2D>
Bgfx2DAppHost::requestCameraObservation(std::string cameraEntityId,
                                        std::uint16_t width,
                                        std::uint16_t height,
                                        std::uint64_t fixedTick,
                                        std::string &error) {
  error.clear();
  if (!renderer_ || cameraEntityId.empty() || width == 0 || height == 0) {
    error = "Camera observation requires an initialized host, camera ID and "
            "positive dimensions.";
    return {};
  }
  renderer_->finishObservation();
  if (renderer_->observation.pending() ||
      (renderer_->operation &&
       renderer_->operation->status ==
           render::CameraObservationStatus2D::Pending)) {
    error = "Camera observation host is busy with a pending capture.";
    return {};
  }
  renderer_->cameraId = std::move(cameraEntityId);
  renderer_->width = width;
  renderer_->height = height;
  renderer_->operation =
      std::make_shared<render::CameraObservationOperation2D>();
  renderer_->operation->requestedTick = fixedTick;
  return renderer_->operation;
}

std::string_view Bgfx2DAppHost::rendererName() const {
  return context_.rendererName();
}

} // namespace demi::runtime
