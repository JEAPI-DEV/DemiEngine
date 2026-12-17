#pragma once

#include "demi/runtime/scene/components/2dcomponents/Camera2DComponent.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace demi::runtime {
struct World;
}

namespace demi::runtime::render {
class BgfxRenderer2D;
class GpuResources;
class RenderCommands;

struct CameraObservation2DConfig {
  std::uint16_t width = 64;
  std::uint16_t height = 64;
  std::uint16_t firstView = 2;
  bool respectFog = true;
};

// Top-left-origin, contiguous HWC RGB8. Pixels belong to this value and carry
// the simulation tick rendered, rather than the later GPU completion tick.
struct CameraObservationImage2D {
  std::uint16_t width = 0;
  std::uint16_t height = 0;
  std::uint64_t fixedTick = 0;
  std::vector<std::uint8_t> rgb;
};

enum class CameraObservationStatus2D { Pending, Ready, Failed, Cancelled };

struct CameraObservationOperation2D {
  std::uint64_t requestedTick = 0;
  CameraObservationStatus2D status = CameraObservationStatus2D::Pending;
  std::optional<CameraObservationImage2D> image;
  std::string error;
  void cancel() {
    if (status == CameraObservationStatus2D::Pending) {
      status = CameraObservationStatus2D::Cancelled;
      error = "Camera observation was cancelled.";
    }
  }
};

// Borrows an existing renderer/device context. Submit only after its previous
// 2D frame is closed, before GraphicsDevice::endFrame(). World simulation
// never advances. Live captures use zero elapsed time; owned offscreen hosts
// explicitly advance visual animation/particles by elapsed simulation time.
class CameraObservation2D {
public:
  CameraObservation2D(GpuResources &resources, RenderCommands &commands,
                      BgfxRenderer2D &renderer);
  ~CameraObservation2D();
  CameraObservation2D(const CameraObservation2D &) = delete;
  CameraObservation2D &operator=(const CameraObservation2D &) = delete;
  [[nodiscard]] bool initialize(CameraObservation2DConfig config,
                                std::string &error);
  [[nodiscard]] bool request(const World &world,
                             const Camera2DComponent &camera, Vec2 position,
                             std::uint64_t fixedTick, std::string &error,
                             float elapsedSimulationSeconds = 0.0F);
  [[nodiscard]] bool request(const World &world,
                             std::string_view cameraEntityId,
                             std::uint64_t fixedTick, std::string &error,
                             float elapsedSimulationSeconds = 0.0F);
  [[nodiscard]] bool pending() const;
  // Pending returns no image and no error. Failed/cancelled reads report error.
  [[nodiscard]] std::optional<CameraObservationImage2D>
  take(std::string &error);

private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace demi::runtime::render
