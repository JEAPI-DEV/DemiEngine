#include "demi/runtime/scripting/bindings/LuaCoreBindings.h"

#include "demi/runtime/profiling/RuntimeProfiler.h"
#include "demi/runtime/diagnostics/DeviceLog.h"
#include "demi/runtime/scripting/bindings/LuaBindingHelpers.h"

#include <sol/sol.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <tuple>

namespace demi::runtime {

void LuaCoreBindingModule::install(LuaScriptHost& host, lua_State* state) const {
  sol::state_view lua(state);

  sol::table debug = lua.create_named_table("Debug");
  debug.set_function("log", [](const std::string& message) {
    deviceLog(deviceLogMessage("lua", message));
  });
  debug.set_function("line", [&host](float x1, float y1, float x2, float y2, sol::optional<float> r, sol::optional<float> g, sol::optional<float> b, sol::optional<float> a, sol::optional<float> width) {
      host.addDebugLine(x1, y1, x2, y2, r.value_or(1.0F), g.value_or(1.0F), b.value_or(1.0F), a.value_or(1.0F), width.value_or(1.0F));
    });
  debug.set_function("clear_lines", [&host] { host.clearDebugLines(); });

  sol::table profile = lua.create_named_table("Profile");
  profile.set_function("enabled", [] { return RuntimeProfiler::enabled(); });
  profile.set_function("scope", [](const std::string& name, const sol::protected_function& callback) {
    ProfileScope scope(name);
    const sol::protected_function_result result = callback();
    if (!result.valid()) {
      const sol::error error = result;
      std::cerr << "[lua] Profile.scope callback failed: " << error.what() << '\n';
      return false;
    }
    return true;
  });

  auto &gameplayInput = host.gameplayInput();
  sol::table input = lua.create_named_table("Input");
  input.set_function("key_down", [&gameplayInput](const std::string &key) {
    return gameplayInput.keyDown(key);
  });
  input.set_function("key_pressed", [&gameplayInput](const std::string &key) {
    return gameplayInput.keyPressed(key);
  });
  input.set_function("key_released", [&gameplayInput](const std::string &key) {
    return gameplayInput.keyReleased(key);
  });
  input.set_function("released", [&gameplayInput](const std::string &action,
                                                  sol::optional<int> player) {
    return gameplayInput.released(action, player.value_or(-1));
  });
  input.set_function("raw_vector", [&gameplayInput](const std::string &action,
                                                    sol::optional<int> player) {
    const Vec2 value = gameplayInput.rawVector(action, player.value_or(-1));
    return std::tuple{value.x, value.y};
  });
  input.set_function("vector", [&gameplayInput](const std::string &action,
                                                sol::optional<int> player) {
    const Vec2 value = gameplayInput.vector(action, player.value_or(-1));
    return std::tuple{value.x, value.y};
  });
  input.set_function("pressed", [&gameplayInput](const std::string &action,
                                                 sol::optional<int> player) {
    return gameplayInput.pressed(action, player.value_or(-1));
  });
  input.set_function("down", [&gameplayInput](const std::string &action,
                                              sol::optional<int> player) {
    return gameplayInput.down(action, player.value_or(-1));
  });
  input.set_function("value", [&gameplayInput](const std::string &action,
                                               sol::optional<int> player) {
    return gameplayInput.value(action, player.value_or(-1));
  });
  input.set_function("source", [&gameplayInput](const std::string &action,
                                                sol::optional<int> player) {
    return gameplayInput.source(action, player.value_or(-1));
  });
  input.set_function("enable_context",
                     [&gameplayInput](const std::string &context) {
                       gameplayInput.enableContext(context);
                     });
  input.set_function("disable_context",
                     [&gameplayInput](const std::string &context) {
                       gameplayInput.disableContext(context);
                     });
  input.set_function("context_enabled",
                     [&gameplayInput](const std::string &context) {
                       return gameplayInput.contextEnabled(context);
                     });
  input.set_function("rebind", [&gameplayInput](const std::string &action,
                                                int binding,
                                                const std::string &control,
                                                sol::optional<int> player) {
    std::string error;
    if (binding <= 0) {
      return std::tuple{false,
                        std::string{"binding index must be one or greater"}};
    }
    const bool success =
        gameplayInput.rebind(action, static_cast<std::size_t>(binding - 1),
                             control, player.value_or(-1), error);
    return std::tuple{success, error};
  });
  input.set_function(
      "save_bindings", [&gameplayInput](const std::string &path) {
        std::string error;
        const bool success = gameplayInput.saveBindings(path, error);
        return std::tuple{success, error};
      });
  input.set_function(
      "load_bindings", [&gameplayInput](const std::string &path) {
        std::string error;
        const bool success = gameplayInput.loadBindings(path, error);
        return std::tuple{success, error};
      });
  input.set_function("assign_gamepad",
                     [&gameplayInput](int device, int player) {
                       return gameplayInput.assignGamepad(device, player);
                     });
  input.set_function("gamepad_count", [&host] {
      const InputState* state = host.inputState();
      return state == nullptr ? std::size_t{0} : state->gamepads.size();
    });
  input.set_function("touch_count", [&host] {
      const InputState* state = host.inputState();
      if (state == nullptr) return std::size_t{0};
      return static_cast<std::size_t>(std::ranges::count_if(state->touches, [](const TouchPoint& touch) {
        return touch.phase != TouchPhase::Ended && touch.phase != TouchPhase::Cancelled;
      }));
    });
  input.set_function("touches", [state, &host] {
      sol::state_view view(state);
      sol::table result = view.create_table();
      const InputState* snapshot = host.inputState();
      if (snapshot == nullptr) return result;
      int index = 1;
      for (const TouchPoint& touch : snapshot->touches) {
        sol::table value = view.create_table();
        value["id"] = touch.id;
        value["phase"] = touch.phase == TouchPhase::Began ? "began" :
                         touch.phase == TouchPhase::Moved ? "moved" :
                         touch.phase == TouchPhase::Ended ? "ended" :
                         touch.phase == TouchPhase::Cancelled ? "cancelled" : "stationary";
        value["x"] = touch.position.x;
        value["y"] = touch.position.y;
        value["dx"] = touch.delta.x;
        value["dy"] = touch.delta.y;
        value["pressure"] = touch.pressure;
        result[index++] = value;
      }
      return result;
    });
  input.set_function("gestures", [state, &host] {
      sol::state_view view(state);
      sol::table result = view.create_table();
      int index = 1;
      for (const demi::runtime::input::GestureEvent& event : host.gestures()) {
        sol::table value = view.create_table();
        value["type"] = event.type == demi::runtime::input::GestureType::Tap ? "tap" :
                        event.type == demi::runtime::input::GestureType::DoubleTap ? "double_tap" :
                        event.type == demi::runtime::input::GestureType::LongPress ? "long_press" :
                        event.type == demi::runtime::input::GestureType::Drag ? "drag" :
                        event.type == demi::runtime::input::GestureType::Pinch ? "pinch" : "rotate";
        value["pointer_id"] = event.pointerId;
        value["x"] = event.position.x;
        value["y"] = event.position.y;
        value["dx"] = event.delta.x;
        value["dy"] = event.delta.y;
        value["value"] = event.value;
        result[index++] = value;
      }
      return result;
    });
  input.set_function("text_entered", [&host] { return host.textEntered(); });
  input.set_function("set_text_input_active", [&host](const bool active) {
      host.applicationServices().setKeyboardVisible(active);
    });
  input.set_function("mouse_down", [&host](const std::string& button) { return host.isMouseDown(button); });
  input.set_function("mouse_position", [&host] { const Vec2 value = host.mousePosition(); return std::tuple{value.x, value.y}; });
  input.set_function("mouse_delta", [&host] { const Vec2 value = host.mouseDelta(); return std::tuple{value.x, value.y}; });
  input.set_function("mouse_scroll", [&host] {
    const Vec2 value = host.mouseScroll();
    return std::tuple{value.x, value.y};
  });
  input.set_function("mouse_world_position", [&host] { const Vec2 value = host.mouseWorldPosition(); return std::tuple{value.x, value.y}; });
  input.set_function("viewport_size", [&host] { const Vec2 value = host.viewportSize(); return std::tuple{value.x, value.y}; });
  input.set_function("ui_pointer_captured", [&host](sol::optional<std::int64_t> pointer) { return host.uiPointerCaptured(pointer.value_or(0)); });

  sol::table time = lua.create_named_table("Time");
  time["delta_time"] = 0.0F;
  time["unscaled_delta_time"] = 0.0F;
  time["time"] = 0.0;
  time["fixed_time"] = 0.0;
  time["frame_count"] = 0;
  time["time_scale"] = 1.0F;
  time["paused"] = false;
  time.set_function("set_paused", [&host](bool paused) { host.setPaused(paused); });
  time.set_function("is_paused", [&host] { return host.paused(); });
  time.set_function("set_scale", [&host](float scale) { host.setTimeScale(scale); });
  time.set_function("get_scale", [&host] { return host.timeScale(); });

  sol::table timer = lua.create_named_table("Timer");
  timer.set_function("delay", [state, &host](float seconds, const sol::function callback) { return luaAddTimer(state, host, seconds, false, callback); });
  timer.set_function("every", [state, &host](float seconds, const sol::function callback) { return luaAddTimer(state, host, seconds, true, callback); });
  timer.set_function("cancel", [&host](std::uint64_t id) { return host.cancelTimer(id); });
  // P6: documented lifetime-bound alias. Timers are already owned by the
  // script host and cancelled on unload; Script.after() in demi.script binds
  // them to an instance. after() == delay() with intent in the name.
  timer.set_function("after", [state, &host](float seconds, const sol::function callback) { return luaAddTimer(state, host, seconds, false, callback); });

  sol::table events = lua.create_named_table("Events");
  events.set_function("subscribe", [state, &host](const std::string& eventName, const sol::function callback) { return luaAddEventSubscription(state, host, eventName, callback); });
  events.set_function("unsubscribe", [&host](std::uint64_t id) { return host.removeEventSubscription(id); });
  events.set_function("emit", [state, &host](const std::string& eventName, sol::optional<sol::object> payload) { return luaEmitEvent(state, host, eventName, payload.value_or(sol::nil)); });

  sol::table scene = lua.create_named_table("Scene");
  scene.set_function("load", [&host](const std::string& sceneId) { return host.requestSceneLoad(sceneId); });
  scene.set_function("reload", [&host] { return host.requestSceneReload(); });
  scene.set_function("prepare", [&host](const std::string& sceneId, sol::optional<bool> additive) { return host.prepareScene(sceneId, additive.value_or(false)); });
  scene.set_function("cancel", [&host] { return host.cancelScenePreparation(); });
  scene.set_function("progress", [&host] { return host.scenePreparationProgress(); });
  scene.set_function("is_prepared", [&host] { return host.scenePrepared(); });
  scene.set_function("activate", [&host] { return host.requestPreparedSceneActivation(); });
  scene.set_function("unload", [&host](const std::string& sceneId) { return host.requestSceneUnload(sceneId); });
  scene.set_function("set_persistent", [&host](const std::string& entityId, bool persistent) { return host.setEntityPersistent(entityId, persistent); });
  scene.set_function("active", [&host] { return host.activeSceneId(); });
  scene.set_function("error", [&host] { return host.sceneFlowError(); });

  sol::table physics = lua.create_named_table("Physics");
  physics.set_function("set_enabled", [&host](bool enabled) {
    host.setPhysicsEnabled(enabled);
  });
  physics.set_function("enabled", [&host] { return host.physicsEnabled(); });
  // P6: typed contact helpers. The engine emits physics_trigger_enter/exit +
  // physics_collision_enter/exit (2D) and physics3d_* (3D); these subscribe
  // with automatic entity matching so scripts stop comparing
  // contact.entity_id/other_entity_id by hand. Returns subscription ids.
  // Implemented via a small Lua closure installed per call: the filter runs
  // in Lua space, so no C++-constructed sol::function is needed.
  physics.set_function("on_trigger", [state, &host](const std::string &entityId, const sol::function callback) {
    sol::state_view lua(state);
    const std::string chunk =
        "local filter, cb = ...\n"
        "return function(payload)\n"
        "  if payload.entity_id ~= filter and payload.other_entity_id ~= filter then return end\n"
        "  cb(payload)\n"
        "end";
    sol::function wrapped = lua.load(chunk)(entityId, callback);
    const std::uint64_t first = luaAddEventSubscription(state, host, "physics_trigger_enter", wrapped);
    const std::uint64_t second = luaAddEventSubscription(state, host, "physics3d_trigger_enter", wrapped);
    return std::tuple{first, second};
  });
  physics.set_function("on_collision", [state, &host](const std::string &entityId, const sol::function callback) {
    sol::state_view lua(state);
    const std::string chunk =
        "local filter, cb = ...\n"
        "return function(payload)\n"
        "  if payload.entity_id ~= filter and payload.other_entity_id ~= filter then return end\n"
        "  cb(payload)\n"
        "end";
    sol::function wrapped = lua.load(chunk)(entityId, callback);
    const std::uint64_t first = luaAddEventSubscription(state, host, "physics_collision_enter", wrapped);
    const std::uint64_t second = luaAddEventSubscription(state, host, "physics3d_collision_enter", wrapped);
    return std::tuple{first, second};
  });

  sol::table application = lua.create_named_table("Application");
  application.set_function("quit", [&host] { host.requestQuit(); });
#if defined(__ANDROID__)
  application.set_function("platform", [] { return "android"; });
#elif defined(_WIN32)
  application.set_function("platform", [] { return "windows"; });
#elif defined(__APPLE__)
  application.set_function("platform", [] { return "macos"; });
#elif defined(__linux__)
  application.set_function("platform", [] { return "linux"; });
#else
  application.set_function("platform", [] { return "unknown"; });
#endif
  application.set_function("set_window_mode", [&host](const std::string& mode) { host.setWindowMode(mode); });
  application.set_function("window_mode", [&host] { return host.windowMode(); });
  application.set_function("set_max_fps", [&host](double maxFps) { host.setMaxFps(static_cast<int>(std::round(maxFps))); });
  application.set_function("max_fps", [&host] { return host.maxFps(); });
  application.set_function("set_mouse_captured", [&host](bool captured) { host.setMouseCaptured(captured); });
  application.set_function("mouse_captured", [&host] { return host.mouseCaptured(); });
  application.set_function("set_mouse_visible", [&host](bool visible) { host.setMouseVisible(visible); });
  application.set_function("mouse_visible", [&host] { return host.mouseVisible(); });
  application.set_function("safe_area", [&host] {
      const auto value = host.applicationServices().safeArea();
      return std::tuple{value.left, value.top, value.right, value.bottom};
    });
  application.set_function("logical_dpi", [&host] { return host.applicationServices().logicalDpi(); });
  application.set_function("ui_scale", [&host] { return host.applicationServices().uiScale(); });
  application.set_function("orientation", [&host] {
      return platform::orientationName(host.applicationServices().orientation());
    });
  application.set_function("request_orientation", [&host](const std::string& value) {
      std::string normalized = value;
      std::ranges::transform(normalized, normalized.begin(), [](const unsigned char c) {
        return static_cast<char>(std::tolower(c));
      });
      const platform::Orientation orientation =
          normalized == "portrait" ? platform::Orientation::Portrait :
          normalized == "landscape" ? platform::Orientation::Landscape :
                                      platform::Orientation::Unspecified;
      host.applicationServices().requestOrientation(orientation);
      return normalized == "portrait" || normalized == "landscape" ||
             normalized == "unspecified";
    });
  application.set_function("keyboard_visible", [&host] { return host.applicationServices().keyboardVisible(); });
  application.set_function("clipboard", [&host] { return host.applicationServices().clipboard(); });
  application.set_function("set_clipboard", [&host](const std::string& value) { host.applicationServices().setClipboard(value); });
  application.set_function("focused", [&host] { return host.applicationServices().focused(); });
  application.set_function("minimized", [&host] { return host.applicationServices().minimized(); });
  application.set_function("suspended", [&host] { return host.applicationServices().suspended(); });
  application.set_function("low_memory_generation", [&host] { return host.applicationServices().lowMemoryGeneration(); });
  application.set_function("user_data_path", [&host] { return host.applicationServices().userDataPath().string(); });
  application.set_function("cache_path", [&host] { return host.applicationServices().cachePath().string(); });
  application.set_function("permission_state", [&host](const std::string& permission) {
    return platform::permissionStateName(
        host.applicationServices().permissionState(permission));
  });
  application.set_function("request_permission", [&host](const std::string& permission) {
    std::string error;
    const bool requested =
        host.applicationServices().requestPermission(permission, error);
    return std::tuple{requested, error};
  });
  application.set_function("take_permission_events", [&host, &lua] {
    sol::table result = lua.create_table();
    int index = 1;
    for (const platform::PermissionEvent& event :
         host.applicationServices().takePermissionEvents()) {
      sol::table item = lua.create_table();
      item["permission"] = event.permission;
      item["state"] = platform::permissionStateName(event.state);
      result[index++] = item;
    }
    return result;
  });
  application.set_function("take_lifecycle_events", [&host, &lua] {
    sol::table result = lua.create_table();
    int index = 1;
    for (const platform::ApplicationLifecycleEvent& event :
         host.applicationServices().takeLifecycleEvents()) {
      sol::table item = lua.create_table();
      item["type"] = event.type;
      item["generation"] = event.generation;
      result[index++] = item;
    }
    return result;
  });
}

} // namespace demi::runtime
