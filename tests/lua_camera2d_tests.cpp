#include "demi/runtime/render/CameraObservation2D.h"
#include "demi/runtime/scene/components/2dcomponents/Camera2DComponent.h"
#include "demi/runtime/scripting/LuaScriptHost.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>

using namespace demi::runtime;
using namespace demi::runtime::render;

namespace {
void execute(LuaScriptHost &host, std::string_view source) {
  const auto result = host.executeConsole(source);
  if (!result.succeeded) {
    std::cerr << result.error << '\n';
  }
  assert(result.succeeded);
}
} // namespace

int main() {
  World world;
  Entity camera;
  camera.id = "camera";
  camera.setComponent(Transform2DComponent{});
  camera.setComponent(Camera2DComponent{});
  world.entities.push_back(std::move(camera));
  InputState input;
  LuaScriptHost host;
  std::string error;
  assert(host.initialize(world, input, nullptr, error));
  execute(host, R"lua(
    assert(Camera2D == nil and CameraCapture2DRequest == nil and CameraImage2D == nil)
    local Camera = require('demi.camera2d')
    local request, error = Camera.capture('camera')
    assert(request == nil and error:find('graphics host', 1, true))
    for _, width in ipairs({0, -1, 1.5, math.huge, 'bad', false, 65536}) do
      request, error = Camera.capture('camera', width, 64)
      assert(request == nil and type(error) == 'string')
    end
  )lua");
  host.advanceFixedTime(1.0F / 60.0F);
  host.advanceFixedTime(0);
  host.advanceFixedTime(-1);
  assert(host.fixedTickCount() == 1);
  std::vector<std::shared_ptr<CameraObservationOperation2D>> operations;
  host.setCameraCaptureHandler([&](const std::string &id, std::uint16_t width,
                                   std::uint16_t height, std::uint64_t tick,
                                   std::string &) {
    assert(id == "camera" && width == 64 && height == 64 && tick == 1);
    auto operation = std::make_shared<CameraObservationOperation2D>();
    operations.push_back(operation);
    return operation;
  });
  execute(host, R"lua(
    local Camera = require('demi.camera2d')
    capture_request = assert(Camera.capture('camera'))
    assert(not capture_request:done())
    local image, error = capture_request:result()
    assert(image == nil and error == nil)
    local missing, message = Camera.capture('missing')
    assert(missing == nil and type(message) == 'string')
  )lua");
  operations.back()->image =
      CameraObservationImage2D{2, 1, 37, {0, 1, 2, 255, 0, 7}};
  operations.back()->status = CameraObservationStatus2D::Ready;
  execute(host, R"lua(
    assert(capture_request:done())
    saved_image = assert(capture_request:result())
    assert(saved_image:width() == 2 and saved_image:height() == 1 and saved_image:tick() == 37)
    local bytes = saved_image:bytes()
    assert(#bytes == 6 and bytes:byte(1) == 0 and bytes:byte(4) == 255 and bytes:byte(6) == 7)
    capture_request:cancel()
    assert(saved_image:bytes() == bytes)
    cancelled_request = assert(require('demi.camera2d').capture('camera'))
    cancelled_request:cancel()
    assert(cancelled_request:done())
    local image, error = cancelled_request:result()
    assert(image == nil and error:find('cancelled', 1, true))
  )lua");
  assert(operations.back()->status == CameraObservationStatus2D::Cancelled);
  execute(host, R"lua(
    failed_request = assert(require('demi.camera2d').capture('camera'))
  )lua");
  operations.back()->status = CameraObservationStatus2D::Failed;
  operations.back()->error = "Injected render failure";
  execute(host, R"lua(
    assert(failed_request:done())
    local image, error = failed_request:result()
    assert(image == nil and error == 'Injected render failure')
    do local abandoned = assert(require('demi.camera2d').capture('camera')) end
    collectgarbage('collect')
  )lua");
  assert(operations.back()->status == CameraObservationStatus2D::Cancelled);
  execute(host, R"lua(
    retiring_request = assert(require('demi.camera2d').capture('camera'))
  )lua");
  const auto pending = operations.back();
  host.destroy();
  assert(pending->status == CameraObservationStatus2D::Cancelled);
  assert(!host.captureCamera2D("camera", 64, 64, error));
  assert(error.find("graphics host") != std::string::npos);
}
