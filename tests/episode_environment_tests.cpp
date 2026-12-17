#include "demi/learning/EpisodeEnvironment.h"
#include "demi/learning/EpisodeSpaces.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace demi::learning;
using Json = nlohmann::json;

template <class Work> void rejects(Work work) {
  bool rejected = false;
  try {
    work();
  } catch (const std::exception &) {
    rejected = true;
  }
  assert(rejected);
}
void threeDimensionalStateEpisode(const std::filesystem::path &storage) {
  EpisodeConfig config{
      .project = std::filesystem::path(DEMI_SOURCE_DIR) /
                 "tests/fixtures/learning_episode_3d/demi.project.json",
      .taskModule = "script://scripts/task.lua",
      .storageRoot = storage,
      .ticksPerAction = 4,
      .maximumSteps = 10};
  EpisodeEnvironment environment(config);
  const auto initial = environment.reset(73, Json::object());
  assert(initial.observation["position"] == Json::array({0, 0, 0}));
  assert(initial.observation["velocity"] == Json::array({0, 0, 0}));
  rejects([&] { (void)environment.step(Json::array({1, 2})); });
  rejects([&] { (void)environment.step(Json::array({1, 2, 11})); });

  const auto moved = environment.step(Json::array({1, 2, 3}));
  assert(moved.info["_demi"]["fixed_tick"] == 4);
  assert(!moved.terminated && !moved.truncated && !moved.image);
  const auto &position = moved.observation.at("position");
  const auto &velocity = moved.observation.at("velocity");
  assert(position.is_array() && position.size() == 3);
  assert(velocity.is_array() && velocity.size() == 3);
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const auto requestedVelocity = static_cast<double>(axis + 1);
    // Only the velocity is authored by Lua. Positive position on all three
    // axes therefore requires the real fixed-step Jolt body integration.
    assert(position[axis].get<double>() > requestedVelocity * 0.02);
    assert(position[axis].get<double>() < requestedVelocity * 0.05);
    assert(std::abs(velocity[axis].get<double>() - requestedVelocity) < 0.02);
  }
  const auto reversed = environment.step(Json::array({-1, 0, 0}));
  assert(reversed.observation["position"][0].get<double>() <
         position[0].get<double>());
  for (const auto axis : {1, 2}) {
    assert(std::abs(reversed.observation["position"][axis].get<double>() -
                    position[axis].get<double>()) < 0.0001);
  }

  const auto repeated = environment.reset(73, Json::object());
  assert(repeated.observation == initial.observation);
  assert(environment.step(Json::array({1, 2, 3})).observation == moved.observation);
}
} // namespace

int main() {
  const auto fixture = std::filesystem::path(DEMI_SOURCE_DIR) /
                       "tests/fixtures/learning_episode/demi.project.json";
  const auto storage =
      std::filesystem::temp_directory_path() /
      ("demi-native-episode-" +
       std::to_string(
           std::chrono::steady_clock::now().time_since_epoch().count()));
  EpisodeConfig config{.project = fixture,
                       .taskModule = "script://scripts/task.lua",
                       .storageRoot = storage,
                       .ticksPerAction = 2,
                       .maximumSteps = 10};
  config.context = {{"testing", true}};
  {
    EpisodeEnvironment env(config);
    rejects([&] { EpisodeEnvironment duplicate(config); });
    rejects([&] { (void)env.step(1); });
    std::thread wrongThread([&] { rejects([&] { (void)env.step(1); }); });
    wrongThread.join();
    const auto published = env.reset(42, {{"wall_enabled", true}});
    assert(published.info["wall_enabled"] == true);
    assert(published.info["_demi"]["fixed_tick"] == 0);
    // Reset callbacks must publish command-buffer mutations before their first
    // observation/capture, rather than relying on a later physics/update tick.
    auto initial = env.reset(42, Json::object());
    assert(initial.info["wall_enabled"] == false);
    assert(initial.info["_demi"]["fixed_tick"] == 0);
    assert(initial.info["startup_state"] == "42");
    assert(initial.info["dirty_storage"] == false);
    const auto firstPath = initial.info["data_path"];
    rejects([&] { (void)env.step(-1); });
    rejects([&] { (void)env.step(3); });
    rejects([&] { (void)env.step(1.5); });
    auto first = env.step(2);
    assert(first.reward == 2 && !first.terminated && !first.truncated);
    assert(first.info["_demi"]["fixed_tick"] == 2);
    assert(first.observation["state"][1] == 2);
    assert(first.observation["state"][2].get<float>() > 0);
    auto done = env.step(2);
    assert(done.reward == 2 && done.terminated && !done.truncated);
    rejects([&] { (void)env.step(2); });
    auto repeated = env.reset(42, Json::object());
    assert(repeated.observation == initial.observation);
    assert(repeated.info["data_path"] != firstPath);
    assert(repeated.info["dirty_storage"] == false);
    assert(env.step(2).observation == first.observation);
    assert(env.reset(43, Json::object()).info["startup_state"] == "43");
    rejects([&] { (void)env.reset(42, {{"bad_reward", true}}); });
    rejects([&] { (void)env.step(1); });
    (void)env.reset(42, Json::object());
    env.close();
    assert(!std::filesystem::exists(firstPath.get<std::string>()));
    rejects([&] { (void)env.step(1); });
    rejects([&] { (void)env.reset(42, Json::object()); });
  }
  config.maximumSteps = 1;
  {
    EpisodeEnvironment env(config);
    (void)env.reset(3, {{"limit", 2}});
    const auto done = env.step(1);
    assert(done.terminated && done.truncated);
    (void)env.reset(3, {{"limit", 100}});
    const auto timeout = env.step(1);
    assert(!timeout.terminated && timeout.truncated);
  }
  config.maximumSteps = 0;
  {
    EpisodeEnvironment env(config);
    (void)env.reset(3, {{"limit", 100}});
    const auto step = env.step(1);
    assert(!step.truncated && step.info["_demi"]["decision_step"] == 1);
  }
  config.context["rgb"] = true;
  {
    EpisodeEnvironment env(config);
    assert(env.describe()["observation_space"]["spaces"]["rgb"]["dtype"] ==
           "uint8");
    bool missingCamera = false;
    try {
      (void)env.reset(42, Json::object());
    } catch (const std::invalid_argument &error) {
      missingCamera =
          std::string(error.what()).find("configure an episode camera") !=
          std::string::npos;
    }
    assert(missingCamera);
    rejects([&] { (void)env.step(1); });
  }
  threeDimensionalStateEpisode(storage);
  validateEpisodeValue({{"type", "MultiDiscrete"}, {"nvec", {2, 3}}}, {1, 2});
  rejects([] {
    validateEpisodeValue({{"type", "MultiDiscrete"}, {"nvec", {2, 3}}}, {2, 2});
  });
  validateEpisodeValue(
      {{"type", "Box"}, {"shape", {2}}, {"low", {-1, 0}}, {"high", {1, 2}}},
      {0.5, 1});
  rejects([] {
    validateEpisodeValue(
        {{"type", "Box"}, {"shape", {2}}, {"low", -1}, {"high", 1}}, {0});
  });
  std::filesystem::remove_all(storage);
  std::cout << "Native episode seed, startup, storage, 2D/3D physics, spaces and "
               "lifecycle passed\n";
}
