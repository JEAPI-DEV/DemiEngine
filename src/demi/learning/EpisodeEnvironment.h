#pragma once

#include "demi/runtime/render/CameraObservation2D.h"

#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace demi::learning {

struct EpisodeConfig {
  std::filesystem::path project;
  std::string taskModule;
  std::filesystem::path storageRoot;
  std::uint32_t ticksPerAction = 1;
  std::uint64_t maximumSteps = 1000;
  std::optional<runtime::render::CameraObservation2DConfig> camera;
  std::string cameraEntity;
  std::string imageKey = "rgb";
  nlohmann::json context = nlohmann::json::object();
};

struct EpisodeResult {
  nlohmann::json observation;
  double reward = 0;
  bool terminated = false;
  bool truncated = false;
  nlohmann::json info = nlohmann::json::object();
  std::optional<runtime::render::CameraObservationImage2D> image;
};

// One engine world per process. The task supplies gameplay semantics in Lua;
// learning code receives values and never implements another simulation.
class EpisodeEnvironment {
public:
  explicit EpisodeEnvironment(EpisodeConfig config);
  ~EpisodeEnvironment();
  EpisodeEnvironment(const EpisodeEnvironment &) = delete;
  EpisodeEnvironment &operator=(const EpisodeEnvironment &) = delete;
  [[nodiscard]] const nlohmann::json &describe() const;
  [[nodiscard]] EpisodeResult reset(std::uint64_t seed,
                                    const nlohmann::json &options);
  [[nodiscard]] EpisodeResult step(const nlohmann::json &action);
  void close();

private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace demi::learning
