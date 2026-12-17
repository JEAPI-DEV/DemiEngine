#pragma once

#include "demi/runtime/app/EmbeddedRuntimeHostServices.h"
#include "demi/runtime/debug/RuntimeDebugSnapshot.h"
#include "demi/runtime/diagnostics/RuntimeLog.h"
#include "demi/runtime/scene/model/SceneTypes.h"
#include "demi/runtime/scripting/LuaScriptHost.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace demi::runtime {

struct World;

struct EmbeddedRuntimeStartOptions {
  std::optional<std::uint64_t> randomSeed;
  std::filesystem::path storageRoot;
  bool audioEnabled = true;
  std::function<bool(LuaScriptHost &, std::string &)> beforeStart;
};

// Owns one in-process game lifetime without owning a platform window or a
// renderer. Hosts provide focused input and render the exposed runtime world.
class EmbeddedRuntimeSession {
public:
  EmbeddedRuntimeSession();
  ~EmbeddedRuntimeSession();

  EmbeddedRuntimeSession(const EmbeddedRuntimeSession &) = delete;
  EmbeddedRuntimeSession &operator=(const EmbeddedRuntimeSession &) = delete;

  [[nodiscard]] bool start(const std::filesystem::path &projectPath,
                           std::string &error, const std::string &sceneId = {},
                           const EmbeddedRuntimeStartOptions &options = {});
  void stop();
  // Services apply to subsequent starts; a running session retains its hooks.
  void setHostServices(EmbeddedRuntimeHostServices services);
  void setPaused(bool paused);
  // Hosts may begin profiling before drawing their UI. The next update/step
  // consumes this frame instead of discarding those earlier measurements.
  void beginProfilerFrame();
  [[nodiscard]] bool update(InputState input, float deltaSeconds,
                            std::uint16_t viewportWidth,
                            std::uint16_t viewportHeight, std::string &error);
  [[nodiscard]] bool step(InputState input, std::uint16_t viewportWidth,
                          std::uint16_t viewportHeight, std::string &error);

  [[nodiscard]] bool isRunning() const;
  [[nodiscard]] bool isPaused() const;
  [[nodiscard]] bool quitRequested() const;
  [[nodiscard]] bool mouseCaptured() const;
  [[nodiscard]] bool mouseVisible() const;
  void releaseMouseCapture();
  [[nodiscard]] const World *world() const;
  [[nodiscard]] World *world();
  [[nodiscard]] float fixedTimestep() const;
  [[nodiscard]] float interpolationAlpha() const;
  [[nodiscard]] std::uint64_t fixedTickCount() const;
  [[nodiscard]] RuntimeDebugSnapshot debugSnapshot() const;
  [[nodiscard]] std::vector<RuntimeLogEntry> runtimeLogs() const;
  [[nodiscard]] LuaScriptHost::ConsoleResult
  executeLuaConsole(std::string_view command);
  [[nodiscard]] bool callModule(const std::string &module,
                                const std::string &function,
                                const nlohmann::json &arguments,
                                nlohmann::json &result, std::string &error);
  void setDebugOverlays(DebugOverlayConfig overlays);
  void setDebugFocus(std::string entityId);
  [[nodiscard]] static std::size_t liveSessionCount();

private:
  class State;
  [[nodiscard]] static bool advance(State &state, InputState input,
                                    float deltaSeconds,
                                    std::uint16_t viewportWidth,
                                    std::uint16_t viewportHeight,
                                    bool oneFixedTick, std::string &error);
  std::unique_ptr<State> state_;
  EmbeddedRuntimeHostServices hostServices_;
};

} // namespace demi::runtime
