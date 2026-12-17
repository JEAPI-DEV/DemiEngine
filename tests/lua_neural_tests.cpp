#include "demi/runtime/assets/RuntimeAssetService.h"
#include "demi/runtime/neural/Model.h"
#include "demi/runtime/scripting/LuaScriptHost.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <thread>
using namespace demi::runtime;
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
  InputState input;
  LuaScriptHost host;
  std::string error;
  assert(host.initialize(world, input, nullptr, error));
  execute(host, R"lua(
    assert(Neural == nil and NeuralTensor == nil and NeuralModel == nil)
    local Neural = require('demi.neural')
    local missing, message = Neural.model('asset://missing')
    assert(missing == nil and message:find('resident'))
    local tensor = assert(Neural.tensor('uint8', {2, 2}, string.char(1, 2, 3, 4)))
    assert(tensor:dtype() == 'uint8' and tensor:device() == 'cpu')
    assert(tensor:shape()[2] == 2 and tensor:byte_count() == 4)
    assert(tensor:bytes() == string.char(1, 2, 3, 4))
    assert(tensor:readback():bytes() == tensor:bytes())
    local invalid, reason = Neural.tensor('float32', {4}, 'bad')
    assert(invalid == nil and type(reason) == 'string')
  )lua");
  execute(host, R"lua(
    local Design = require('demi.neural.design')
    assert(NeuralDesign == nil)
    local function make()
      local graph = Design.graph()
      local rgb = graph:input('rgb', {dtype = 'uint8', shape = {64, 64, 3}})
      local velocity = graph:input('velocity', {dtype = 'float32', shape = {2}})
      rgb = graph:op('permute', rgb, {dims = {0, 3, 1, 2}})
      rgb = graph:op('float', rgb)
      rgb = graph:op('scale', rgb, {value = 1 / 255})
      rgb = graph:layer('Conv2d', {in_channels = 3, out_channels = 16, kernel_size = 3}, rgb)
      rgb = graph:sequential(rgb, {{module = 'ReLU'}, {module = 'Flatten'}})
      local fused = graph:op('concat', {rgb, velocity}, {dim = 1}, 'fused')
      local built = graph:build({features = fused})
      assert(built.format_version == 1 and built.nodes[1].id == 'node_1')
      assert(built.nodes[4].module == 'Conv2d' and built.outputs.features == 'fused')
      built.inputs[1].shape[1] = 1
      assert(graph:build({features = fused}).inputs[1].shape[1] == 64)
      assert(not pcall(function() graph:input('rgb', {dtype = 'float32', shape = {1}}) end))
      assert(not pcall(function() graph:op('concat', {'missing'}, {}) end))
      assert(not pcall(function() graph:build({features = 'missing'}) end))
      return graph:build({features = fused})
    end
    local scalarGraph = Design.graph()
    local scalar = scalarGraph:input('action', {dtype = 'int64', shape = {}})
    local scalarSnapshot = scalarGraph:build({features = scalar})
    assert(scalarSnapshot.inputs[1].dtype == 'int64')
    assert(next(scalarSnapshot.inputs[1].shape) == nil)
    scalarSnapshot.inputs[1].shape[1] = 2
    assert(next(scalarGraph:build({features = scalar}).inputs[1].shape) == nil)
    local first, second = make(), make()
    for index, node in ipairs(first.nodes) do
      assert(node.id == second.nodes[index].id)
    end
  )lua");
  const auto path = std::filesystem::path(__FILE__).parent_path() /
                    "fixtures/neural/recurrent.onnx";
  demi::AssetRegistry registry;
  registry.projectDirectory = path.parent_path();
  registry.assets.push_back({.id = "asset://test/policy",
                             .type = "NeuralModel",
                             .settingsJson = R"({"provider":"cpu"})",
                             .sourcePath = path,
                             .sourcePaths = {path}});
  ProjectData project;
  project.projectDirectory = registry.projectDirectory;
  RuntimeAssetService assets;
  demi::Diagnostics diagnostics;
  assert(assets.configure(project, registry, &diagnostics));
  host.setRuntimeAssetService(&assets);
  execute(host, R"lua(
    local Assets = require('demi.assets')
    asset_request = Assets.load('asset://test/policy')
    assert(asset_request ~= 0)
  )lua");
  const auto loadDeadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!host.neuralService().model("asset://test/policy")) {
    assets.update();
    assert(std::chrono::steady_clock::now() < loadDeadline);
    std::this_thread::yield();
  }
  execute(host, R"lua(
    local Neural = require('demi.neural')
    policy = assert(Neural.model('asset://test/policy'))
    assert(policy:execution_info().actual_provider == 'cpu')
    assert(#policy:signature().inputs == 2)
    observation = assert(Neural.tensor('float32', {1,2}, string.pack('ff',1,2)))
    memory = assert(Neural.tensor('float32', {1,2}, string.pack('ff',3,4)))
    request = assert(Neural.submit(policy, {observation=observation,state_in=memory}, nil,
                                   {sequence=17,label='actor'}))
    assert(request:tag().sequence == 17 and request:tag().label == 'actor')
    local rejected, reason = Neural.submit(policy, {observation='bad'})
    assert(rejected == nil and reason:find('Inputs'))
  )lua");
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (true) {
    const auto check = host.executeConsole("request:done()");
    assert(check.succeeded && check.values.size() == 1);
    if (check.values.front() == "true") {
      break;
    }
    assert(std::chrono::steady_clock::now() < deadline);
    std::this_thread::yield();
  }
  execute(host, R"lua(
    local outputs, error = request:result()
    assert(error == nil)
    local timing = request:timing()
    assert(timing.execution_complete and timing.queue_ms >= 0 and timing.execution_ms >= 0)
    local x,y = string.unpack('ff', outputs.action:readback():bytes())
    assert(x == 4 and y == 6)
    next_memory = outputs.state_out
  )lua");
  assert(assets.unload("asset://test/policy"));
  execute(host, R"lua(
    local Neural = require('demi.neural')
    assert(Neural.model('asset://test/policy') == nil)
    assert(policy:signature().inputs[1].name ~= nil)
  )lua");
  host.neuralService().invalidate();
  execute(host, R"lua(
    local Neural = require('demi.neural')
    local outputs,error = request:result()
    assert(outputs == nil and error == 'stale_epoch')
    local rejected, reason = Neural.submit(policy, {observation=observation,state_in=memory}, nil,
                                          {epoch=Neural.epoch()-1})
    assert(rejected == nil and reason:find('stale'))
    request = assert(Neural.submit(policy, {observation=observation,state_in=next_memory}))
    request:cancel()
    assert(request:done())
  )lua");
  host.destroy();
  std::cout << "Lua neural tests passed\n";
}
