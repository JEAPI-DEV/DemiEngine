#include "demi/learning/EpisodeEnvironment.h"
#include "demi/learning/EpisodeSpaces.h"
#include "demi/runtime/app/CameraObservationHost2D.h"
#include "demi/runtime/app/EmbeddedRuntimeSession.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <thread>
#include <utility>

namespace demi::learning {
namespace {
using Json = nlohmann::json;
std::atomic<bool> activeEnvironment = false;

struct ProcessOwner {
  ProcessOwner() {
    if (activeEnvironment.exchange(true)) {
      throw std::runtime_error("Only one episode environment may be active per "
                               "process; use process workers.");
    }
  }
  ~ProcessOwner() { release(); }
  void release() {
    if (owned) {
      activeEnvironment = false;
      owned = false;
    }
  }
  bool owned = true;
};
} // namespace

struct EpisodeEnvironment::State {
  explicit State(EpisodeConfig settings) : config(std::move(settings)) {}
  ~State() { stop(); }
  void requireOwnerThread() const {
    if (std::this_thread::get_id() != thread) {
      throw std::runtime_error("Episode calls must stay on their creating "
                               "thread; use process workers.");
    }
  }
  void stop() {
    session.stop();
    camera.reset();
    std::error_code ignored;
    if (!storage.empty()) {
      std::filesystem::remove_all(storage, ignored);
      storage.clear();
    }
  }
  ProcessOwner owner;
  const std::thread::id thread = std::this_thread::get_id();
  EpisodeConfig config;
  std::filesystem::path storage;
  std::unique_ptr<runtime::render::CameraObservationHost2D> camera;
  runtime::EmbeddedRuntimeSession session;
  Json descriptor;
  std::uint64_t episode = 0;
  std::uint64_t seed = 0;
  std::uint64_t steps = 0;
  std::uint64_t previousCaptureTick = 0;
  bool needsReset = true;
  bool closed = false;

  Json call(const std::string &function,
            const Json &arguments = Json::array()) {
    Json result;
    std::string error;
    if (!session.callModule(config.taskModule, function, arguments, result,
                            error)) {
      throw std::runtime_error(error);
    }
    return result;
  }

  void prepare(std::uint64_t episodeSeed) {
    needsReset = true;
    session.stop();
    if (camera) {
      camera->resetVisualSimulation();
    }
    seed = episodeSeed;
    steps = 0;
    previousCaptureTick = 0;
    const auto episodeStorage =
        storage / ("episode-" + std::to_string(++episode));
    std::filesystem::create_directories(episodeStorage);
    std::string error;
    if (!session.start(
            config.project, error, {},
            {.randomSeed = seed,
             .storageRoot = episodeStorage,
             .audioEnabled = false,
             .beforeStart = [context = this](runtime::LuaScriptHost &host,
                                             std::string &error) {
               Json ignored;
               return host.callModule(context->config.taskModule, "configure",
                                      Json::array({context->config.context}),
                                      ignored, error, true);
             }})) {
      throw std::runtime_error(error);
    }
    session.setPaused(true);
    const auto discoveredDescriptor = call("describe");
    if (!descriptor.is_null() && discoveredDescriptor != descriptor) {
      throw std::invalid_argument(
          "Episode spaces must remain stable across resets.");
    }
    descriptor = discoveredDescriptor;
    if (camera) {
      const auto &image =
          descriptor.at("observation_space").at("spaces").at(config.imageKey);
      const auto &cameraConfig = *config.camera;
      if (image.at("shape") !=
              Json::array({cameraConfig.height, cameraConfig.width, 3}) ||
          image.value("dtype", "") != "uint8") {
        throw std::invalid_argument("Camera observation space must match the "
                                    "configured HWC uint8 image.");
      }
    }
  }

  EpisodeResult observe() {
    const auto result = call("observe");
    EpisodeResult observed;
    observed.observation = result.at("observation");
    if (!result.at("reward").is_number() ||
        !result.at("terminated").is_boolean() ||
        (result.contains("truncated") && !result["truncated"].is_boolean())) {
      throw std::invalid_argument("Episode observe needs numeric reward and "
                                  "boolean termination flags.");
    }
    observed.reward = result["reward"].get<double>();
    if (!std::isfinite(observed.reward)) {
      throw std::invalid_argument("Episode reward must be finite.");
    }
    observed.terminated = result["terminated"].get<bool>();
    observed.truncated = result.value("truncated", false);
    observed.info = result.value("info", Json::object());
    if (!observed.info.is_object()) {
      throw std::invalid_argument("Episode info must be an object.");
    }
    const auto &space = descriptor.at("observation_space");
    if (!camera && space.value("type", "") == "Dict" &&
        space.at("spaces").contains(config.imageKey) &&
        observed.observation.is_object() &&
        !observed.observation.contains(config.imageKey)) {
      throw std::invalid_argument(
          "Episode observation is missing '" + config.imageKey +
          "'; configure an episode camera for rendered image observations.");
    }
    validateEpisodeValue(descriptor.at("observation_space"),
                         observed.observation,
                         camera ? config.imageKey : std::string_view{});
    return observed;
  }

  void finish(EpisodeResult &result) {
    result.info["_demi"] = {{"seed", seed},
                            {"fixed_tick", session.fixedTickCount()},
                            {"decision_step", steps}};
    if (camera) {
      std::string error;
      const auto currentTick = session.fixedTickCount();
      const auto elapsedTicks = currentTick - previousCaptureTick;
      const auto elapsedSeconds =
          static_cast<float>(elapsedTicks) * session.fixedTimestep();
      result.image = camera->capture(*session.world(), config.cameraEntity,
                                     currentTick, error, elapsedSeconds);
      if (!result.image) {
        throw std::runtime_error("Episode camera capture failed: " + error);
      }
      previousCaptureTick = currentTick;
    }
  }
};

EpisodeEnvironment::EpisodeEnvironment(EpisodeConfig config)
    : state_(std::make_unique<State>(std::move(config))) {
  if (runtime::EmbeddedRuntimeSession::liveSessionCount() != 0) {
    throw std::runtime_error(
        "Episode environments require a dedicated engine process.");
  }
  if (state_->config.project.empty() || state_->config.storageRoot.empty() ||
      state_->config.taskModule.empty() || state_->config.ticksPerAction == 0) {
    throw std::invalid_argument("Episode needs project, task module, storage "
                                "root and positive ticks_per_action.");
  }
  state_->config.project = std::filesystem::absolute(state_->config.project);
  if (std::filesystem::is_directory(state_->config.project)) {
    state_->config.project /= "demi.project.json";
  }
  state_->config.storageRoot =
      std::filesystem::absolute(state_->config.storageRoot);
  std::filesystem::create_directories(state_->config.storageRoot);
  const auto stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  for (unsigned attempt = 0; attempt < 128; ++attempt) {
    auto candidate =
        state_->config.storageRoot / (".demi-episode-" + std::to_string(stamp) +
                                      "-" + std::to_string(attempt));
    if (std::filesystem::create_directory(candidate)) {
      state_->storage = std::move(candidate);
      break;
    }
  }
  if (state_->storage.empty()) {
    throw std::runtime_error(
        "Could not reserve a private episode storage directory.");
  }

  if (state_->config.camera) {
    if (state_->config.cameraEntity.empty() ||
        state_->config.imageKey.empty()) {
      throw std::invalid_argument(
          "Episode camera needs an entity ID and observation key.");
    }
    state_->camera =
        std::make_unique<runtime::render::CameraObservationHost2D>();
    std::string error;
    if (!state_->camera->initialize(*state_->config.camera, error)) {
      throw std::runtime_error(error);
    }
    state_->session.setHostServices(state_->camera->hostServices());
  }
  state_->prepare(0);
}

EpisodeEnvironment::~EpisodeEnvironment() = default;

const Json &EpisodeEnvironment::describe() const {
  state_->requireOwnerThread();
  return state_->descriptor;
}

EpisodeResult EpisodeEnvironment::reset(std::uint64_t seed,
                                        const Json &options) {
  state_->requireOwnerThread();
  if (state_->closed) {
    throw std::runtime_error("Episode environment is closed.");
  }
  if (!options.is_object() ||
      seed > static_cast<std::uint64_t>(
                 std::numeric_limits<std::int64_t>::max())) {
    throw std::invalid_argument(
        "Reset needs object options and a nonnegative Lua integer seed.");
  }
  state_->prepare(seed);
  state_->call("reset", Json::array({seed, options}));
  auto result = state_->observe();
  if (result.terminated || result.truncated) {
    throw std::invalid_argument(
        "Episode reset must produce a nonterminal initial state.");
  }
  state_->finish(result);
  state_->needsReset = false;
  return result;
}

EpisodeResult EpisodeEnvironment::step(const Json &action) {
  state_->requireOwnerThread();
  if (state_->closed || state_->needsReset) {
    throw std::runtime_error("Episode reset is required before stepping.");
  }
  validateEpisodeValue(state_->descriptor.at("action_space"), action);
  state_->needsReset = true;
  state_->call("action", Json::array({action}));
  double reward = 0;
  EpisodeResult result;
  for (std::uint32_t tick = 0; tick < state_->config.ticksPerAction; ++tick) {
    std::string error;
    if (!state_->session.step({}, 960, 540, error)) {
      throw std::runtime_error(error);
    }
    result = state_->observe();
    reward += result.reward;
    if (!std::isfinite(reward)) {
      throw std::invalid_argument("Accumulated episode reward must be finite.");
    }
    if (result.terminated || result.truncated) {
      break;
    }
  }
  result.reward = reward;
  ++state_->steps;
  if (state_->config.maximumSteps != 0 &&
      state_->steps >= state_->config.maximumSteps) {
    result.truncated = true;
  }
  state_->finish(result);
  state_->needsReset = result.terminated || result.truncated;
  return result;
}

void EpisodeEnvironment::close() {
  state_->requireOwnerThread();
  if (state_ && !state_->closed) {
    state_->stop();
    state_->closed = true;
    state_->owner.release();
  }
}
} // namespace demi::learning
