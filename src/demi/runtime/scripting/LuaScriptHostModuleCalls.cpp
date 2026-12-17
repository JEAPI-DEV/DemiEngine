#include "demi/runtime/scripting/LuaScriptHost.h"
#include "demi/runtime/scripting/annotations/LuaModulePath.h"
#include "demi/runtime/scripting/bindings/LuaJsonBridge.h"

#include <sol/sol.hpp>
#include <stdexcept>

namespace demi::runtime {

bool LuaScriptHost::callModule(const std::string &module,
                               const std::string &function,
                               const nlohmann::json &arguments,
                               nlohmann::json &result, std::string &error,
                               const bool optionalFunction) {
  error.clear();
  if (state_ == nullptr || project_ == nullptr ||
      !module.starts_with("script://scripts/") || !module.ends_with(".lua") ||
      !arguments.is_array()) {
    error = "Module calls need a running project, a script://scripts/*.lua URI "
            "and an argument array.";
    return false;
  }
  const auto relative =
      std::filesystem::path(module.substr(9)).lexically_normal();
  if (relative.is_absolute() || relative.empty() ||
      *relative.begin() != "scripts") {
    error = "Module call URI must stay inside the project's scripts directory.";
    return false;
  }
  try {
    auto *state = static_cast<lua_State *>(state_);
    sol::state_view lua(state);
    sol::protected_function require = lua["require"];
    auto loaded = require(LuaModulePath::moduleName(module));
    if (!loaded.valid()) {
      throw sol::error(loaded);
    }
    sol::object object = loaded.get<sol::object>();
    if (object.get_type() != sol::type::table) {
      throw std::invalid_argument("Module must return a table.");
    }
    sol::object callback =
        object.as<sol::table>().raw_get<sol::object>(function);
    if (optionalFunction && callback.get_type() == sol::type::nil) {
      result = nullptr;
      return true;
    }
    if (callback.get_type() != sol::type::function) {
      throw std::invalid_argument("Module function is missing: " + function);
    }
    std::vector<sol::object> values;
    values.reserve(arguments.size());
    for (const auto &argument : arguments) {
      values.push_back(jsonToLuaDataObject(state, argument));
    }
    auto returned =
        callback.as<sol::protected_function>()(sol::as_args(values));
    if (!returned.valid()) {
      throw sol::error(returned);
    }
    result = returned.return_count() == 0
                 ? nlohmann::json(nullptr)
                 : luaObjectToJson(returned.get<sol::object>());
    // Native module calls complete outside the update/fixed-update dispatch
    // boundaries. Publish queued mutations before the caller observes/captures
    // the world, without advancing simulation to make those changes visible.
    flushWorldCommands();
    return true;
  } catch (const std::exception &failure) {
    error = module + ":" + function + ": " + failure.what();
    return false;
  }
}

} // namespace demi::runtime
