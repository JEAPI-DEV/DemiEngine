#pragma once

#include "demi/runtime/app/EmbeddedRuntimeHostServices.h"
#include "demi/runtime/render/CameraObservation2D.h"

namespace demi::runtime::render {
// Real GPU offscreen host for embedded simulation/training. It is separate from
// numeric DEMI_HEADLESS and must outlive any session using its host services.
class CameraObservationHost2D {
public:
  CameraObservationHost2D();
  ~CameraObservationHost2D();
  CameraObservationHost2D(const CameraObservationHost2D &) = delete;
  CameraObservationHost2D &operator=(const CameraObservationHost2D &) = delete;
  [[nodiscard]] bool initialize(CameraObservation2DConfig config,
                                std::string &error);
  [[nodiscard]] EmbeddedRuntimeHostServices hostServices();
  void resetVisualSimulation();
  [[nodiscard]] std::optional<CameraObservationImage2D>
  capture(const World &world, std::string_view cameraEntityId,
          std::uint64_t fixedTick, std::string &error,
          float elapsedSimulationSeconds = 0.0F);
  [[nodiscard]] std::optional<CameraObservationImage2D>
  capture(const World &world, const Camera2DComponent &camera, Vec2 position,
          std::uint64_t fixedTick, std::string &error,
          float elapsedSimulationSeconds = 0.0F);

private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace demi::runtime::render
