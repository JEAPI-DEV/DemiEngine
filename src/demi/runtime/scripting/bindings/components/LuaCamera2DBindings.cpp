#include "demi/runtime/scripting/bindings/components/LuaCamera2DBindings.h"

#include "demi/runtime/render/CameraObservation2D.h"
#include "demi/runtime/scripting/LuaScriptHost.h"

#include <sol/sol.hpp>

#include <cmath>
#include <limits>
#include <memory>

namespace demi::runtime {
namespace {
using Operation = render::CameraObservationOperation2D;
using Status = render::CameraObservationStatus2D;
using Result = std::tuple<sol::object, sol::object>;

struct CaptureHandle {
  std::shared_ptr<Operation> operation;
  ~CaptureHandle() {
    if (operation) {
      operation->cancel();
    }
  }
};

struct ImageHandle {
  std::shared_ptr<const Operation> operation;
  const render::CameraObservationImage2D &image() const {
    return *operation->image;
  }
};

Result failure(lua_State *state, const std::string &error) {
  return {sol::make_object(state, sol::nil), sol::make_object(state, error)};
}

Result captureResult(const CaptureHandle &handle, lua_State *state) {
  const auto &operation = *handle.operation;
  if (operation.status == Status::Ready && operation.image) {
    return {sol::make_object(state, ImageHandle{handle.operation}),
            sol::make_object(state, sol::nil)};
  }
  if (operation.status == Status::Pending) {
    return {sol::make_object(state, sol::nil),
            sol::make_object(state, sol::nil)};
  }
  return failure(state, operation.error.empty() ? "Camera capture failed."
                                                : operation.error);
}

std::optional<std::uint16_t> dimension(sol::optional<sol::object> value) {
  if (!value || *value == sol::nil) {
    return 64;
  }
  if (value->get_type() != sol::type::number) {
    return std::nullopt;
  }
  const double number = value->as<double>();
  if (!std::isfinite(number) || number < 1 ||
      number > std::numeric_limits<std::uint16_t>::max() ||
      std::floor(number) != number) {
    return std::nullopt;
  }
  return static_cast<std::uint16_t>(number);
}
} // namespace

void LuaCamera2DBindingModule::install(LuaScriptHost &host,
                                       lua_State *state) const {
  sol::state_view lua(state);
  lua.new_usertype<CaptureHandle>(
      "CameraCapture2DRequest", sol::no_constructor, "done",
      [](const CaptureHandle &handle) {
        return handle.operation->status != Status::Pending;
      },
      "result",
      [](const CaptureHandle &handle, sol::this_state current) {
        return captureResult(handle, current);
      },
      "cancel", [](CaptureHandle &handle) { handle.operation->cancel(); });
  lua.new_usertype<ImageHandle>(
      "CameraImage2D", sol::no_constructor, "width",
      [](const ImageHandle &handle) { return handle.image().width; }, "height",
      [](const ImageHandle &handle) { return handle.image().height; }, "tick",
      [](const ImageHandle &handle) { return handle.image().fixedTick; },
      "bytes",
      [](const ImageHandle &handle) {
        const auto &pixels = handle.image().rgb;
        return std::string(reinterpret_cast<const char *>(pixels.data()),
                           pixels.size());
      });
  lua["CameraCapture2DRequest"] = sol::nil;
  lua["CameraImage2D"] = sol::nil;
  sol::table camera = lua.create_named_table("Camera2D");
  camera.set_function(
      "capture",
      [&host](const std::string &entityId, sol::optional<sol::object> width,
              sol::optional<sol::object> height,
              sol::this_state current) -> Result {
        const auto requestedWidth = dimension(width);
        const auto requestedHeight = dimension(height);
        if (!requestedWidth || !requestedHeight) {
          return failure(current, "Camera capture dimensions must be positive "
                                  "integers no larger than 65535.");
        }
        std::string error;
        auto operation = host.captureCamera2D(entityId, *requestedWidth,
                                              *requestedHeight, error);
        if (!operation) {
          return failure(current, error.empty()
                                      ? "Camera capture could not be queued."
                                      : error);
        }
        auto handle = std::make_shared<CaptureHandle>();
        handle->operation = std::move(operation);
        return {sol::make_object(current, std::move(handle)),
                sol::make_object(current, sol::nil)};
      });
}
} // namespace demi::runtime
