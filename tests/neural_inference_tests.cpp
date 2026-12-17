#include "demi/runtime/neural/ModelAssetLoader.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <thread>

using namespace demi::runtime;
using namespace demi::runtime::neural;
namespace {
void expect(bool value, const std::string &message) {
  if (!value) {
    throw std::runtime_error(message);
  }
}
class StderrCapture {
public:
  StderrCapture() : previous_(std::cerr.rdbuf(output_.rdbuf())) {}
  ~StderrCapture() { std::cerr.rdbuf(previous_); }
  [[nodiscard]] std::string text() const { return output_.str(); }

private:
  std::ostringstream output_;
  std::streambuf *previous_;
};

template <typename Function> void rejects(Function function) {
  bool rejected = false;
  try {
    function();
  } catch (const std::exception &) {
    rejected = true;
  }
  expect(rejected, "Invalid neural input was accepted");
}
std::filesystem::path fixture(std::string_view name) {
  return std::filesystem::path(__FILE__).parent_path() / "fixtures/neural" /
         name;
}
std::vector<std::uint8_t> modelBytes(std::string_view name) {
  std::ifstream input(fixture(name), std::ios::binary);
  expect(bool(input), "Cannot read ONNX regression fixture");
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}
template <typename Value>
Tensor tensor(DType type, std::vector<std::int64_t> shape,
              std::initializer_list<Value> values) {
  std::vector<std::uint8_t> bytes(values.size() * sizeof(Value));
  std::memcpy(bytes.data(), values.begin(), bytes.size());
  return Tensor::fromBytes(type, std::move(shape), std::move(bytes));
}
Tensor floats(std::initializer_list<float> values) {
  return tensor(DType::Float32, {1, 2}, values);
}
TensorMap await(const std::shared_ptr<InferenceOperation> &operation) {
  expect(operation->completion()->wait({}, std::chrono::seconds(5)) ==
             AsyncWaitResult::Ready,
         "Inference did not finish within the bounded wait");
  expect(operation->error().empty(), operation->error());
  const auto output = operation->result();
  expect(output.has_value(), "Completed inference has no result");
  const auto timing = operation->timing();
  expect(timing.executionComplete && timing.queueMilliseconds >= 0.0 &&
             timing.executionMilliseconds >= 0.0,
         "Completed inference did not publish native worker timing");
  return *output;
}
void values(const Tensor &value, std::initializer_list<float> expected) {
  const auto host = value.readback();
  expect(host.dtype() == DType::Float32 &&
             host.elementCount() == expected.size(),
         "Output shape/dtype mismatch");
  std::vector<float> result(expected.size());
  std::memcpy(result.data(), host.bytes().data(), host.byteCount());
  expect(std::equal(result.begin(), result.end(), expected.begin()),
         "ONNX output differs from expected values");
}
void tensorContracts() {
  expect(tensor(DType::Float32, {}, {3.5F}).elementCount() == 1,
         "Scalar shape is not one element");
  expect(Tensor::fromBytes(DType::UInt8,
                           {0, std::numeric_limits<std::int64_t>::max()}, {})
                 .elementCount() == 0,
         "Zero-sized tensor overflowed a later dimension");
  rejects([] { Tensor::fromBytes(DType::Float32, {-1}, {}); });
  rejects([] {
    Tensor::fromBytes(DType::Float32, {2}, std::vector<std::uint8_t>(4));
  });
  rejects([] { Tensor::fromBytes(DType::Bool, {1}, {2}); });
  rejects(
      [] { Tensor::fromBytes(DType::Float32, {INT64_MAX, INT64_MAX}, {}); });
  auto source = std::vector<std::uint8_t>{3};
  const auto owned = Tensor::fromBytes(DType::UInt8, {1}, source);
  source[0] = 9;
  expect(owned.bytes()[0] == 3, "Tensor borrowed mutable caller storage");
}
void typedOutputsAndInvalidModels() {
  NeuralService service;
  const auto model =
      Model::load(modelBytes("typed_identity.onnx"), {.provider = "cpu"});
  expect(!model->executionInfo().cpu_fallback,
         "Explicit CPU choice was classified as fallback");
  TensorMap inputs;
  inputs.emplace("scalar", tensor(DType::Float32, {}, {3.5F}));
  inputs.emplace("tokens", tensor<std::int64_t>(DType::Int64, {3}, {9, -4, 2}));
  inputs.emplace("pixels",
                 Tensor::fromBytes(DType::UInt8, {4}, {1, 2, 3, 255}));
  inputs.emplace("mask", Tensor::fromBytes(DType::Bool, {2}, {0, 1}));
  const auto outputs = await(service.submit(model, inputs));
  for (const auto &[name, input] : inputs) {
    const auto &output = outputs.at(name + "_out");
    const auto host = output.readback();
    expect(host.dtype() == input.dtype() && host.shape() == input.shape() &&
               std::ranges::equal(host.bytes(), input.bytes()),
           "Typed identity output was not preserved");
  }
  const auto unsupported = modelBytes("unsupported_string.onnx");
  const auto external = modelBytes("external.onnx");
  rejects([&] {
    static_cast<void>(Model::load(unsupported, {.provider = "cpu"}));
  });
  rejects(
      [] { Model::load(modelBytes("external.onnx"), {.provider = "cpu"}); });
  rejects(
      [] { Model::load(modelBytes("recurrent.onnx"), {.provider = "azure"}); });
}
void recurrentStatesAndDeviceOwnership() {
  auto service = std::make_shared<NeuralService>();
  auto model = Model::load(modelBytes("recurrent.onnx"));
  const auto &execution = model->executionInfo();
  std::cout << "Neural provider: " << execution.actual_provider
            << ", resident tensors=" << execution.resident_tensors
            << ", fallback=" << execution.cpu_fallback << '\n';
  if (const auto *required = std::getenv("DEMI_NEURAL_REQUIRE_GPU");
      required && std::string_view(required) == "1") {
    expect(execution.actual_provider != "cpu",
           "GPU qualification fell back to CPU");
    if (execution.actual_provider == "cuda") {
      expect(execution.resident_tensors, execution.transfer_reason);
    }
  }
  if (execution.cpu_fallback) {
    expect(!execution.fallback_reason.empty(),
           "CPU fallback has no diagnostic");
  }
  expect(model->signature().inputs.size() == 2 && model->sourceBytes() > 0,
         "Model signature is missing");
  service->publish("asset://test/model", model);
  auto held = service->model("asset://test/model");
  service->unload("asset://test/model");
  expect(!service->model("asset://test/model") && held,
         "Unloading invalidated a held model");
  const auto observation = held->upload(floats({1, 2}));
  auto first = await(
      service->submit(held, {{"observation", observation},
                             {"state_in", held->upload(floats({3, 4}))}}));
  values(first.at("action"), {4, 6});
  auto independent = await(
      service->submit(held, {{"observation", observation},
                             {"state_in", held->upload(floats({10, 20}))}}));
  values(independent.at("state_out"), {11, 22});
  auto next =
      await(service->submit(held, {{"observation", observation},
                                   {"state_in", first.at("state_out")}}));
  values(next.at("state_out"), {5, 8});
  // Batched rows retain separate NPC state through repeated resident execution.
  const auto batchedObservation = held->upload(
      tensor(DType::Float32, {2, 2}, {1.F, 2.F, 10.F, 20.F}));
  const auto batchedState = held->upload(
      tensor(DType::Float32, {2, 2}, {3.F, 4.F, 30.F, 40.F}));
  const auto batchedFirst = await(service->submit(
      held, {{"observation", batchedObservation}, {"state_in", batchedState}}));
  values(batchedFirst.at("state_out"), {4, 6, 40, 60});
  const auto batchedNext = await(service->submit(
      held, {{"observation", batchedObservation},
             {"state_in", batchedFirst.at("state_out")}}));
  values(batchedNext.at("state_out"), {5, 8, 50, 80});
  if (execution.resident_tensors) {
    expect(first.at("state_out").device().provider != "cpu",
           "Recurrent output was copied to host implicitly");
    rejects([&] { first.at("state_out").bytes(); });
  }
  auto malformed = service->submit(
      held, {{"observation", observation},
             {"state_in", tensor(DType::Float32, {2}, {1.F, 2.F})}});
  malformed->completion()->wait({}, std::chrono::seconds(5));
  expect(!malformed->error().empty() && !malformed->result(),
         "Wrong-rank inference input was accepted");
  auto completed = service->submit(
      held, {{"observation", observation}, {"state_in", floats({0, 0})}}, {},
      {service->epoch(), 73, "agent-a"});
  await(completed);
  const auto oldEpoch = service->epoch();
  service->invalidate();
  expect(
      !completed->result() && completed->error() == "stale_epoch" &&
          completed->tag().sequence == 73,
      "Epoch invalidation published a stale result or lost request identity");
  rejects([&] { service->submit(held, {}, {}, {oldEpoch, 74, {}}); });
  service->shutdown();
  values(next.at("state_out"), {5, 8});
}
void deviceTensorAcrossModels() {
  NeuralService service;
  TensorMap retained;
  {
    auto allocationModel = Model::load(modelBytes("recurrent.onnx"));
    auto identityModel = Model::load(modelBytes("typed_identity.onnx"));
    if (!allocationModel->executionInfo().resident_tensors ||
        !identityModel->executionInfo().resident_tensors) {
      return;
    }
    TensorMap inputs;
    inputs.emplace("scalar",
                   allocationModel->upload(tensor(DType::Float32, {}, {3.5F})));
    inputs.emplace("tokens",
                   tensor<std::int64_t>(DType::Int64, {3}, {9, -4, 2}));
    inputs.emplace("pixels",
                   Tensor::fromBytes(DType::UInt8, {4}, {1, 2, 3, 255}));
    inputs.emplace("mask", Tensor::fromBytes(DType::Bool, {2}, {0, 1}));
    retained =
        await(service.submit(identityModel, std::move(inputs), {"scalar_out"}));
  }
  service.shutdown();
  values(retained.at("scalar_out"), {3.5F});
}

void cancellationAndQueueAdmission() {
  auto model = Model::load(modelBytes("cancellable.onnx"), {.provider = "cpu"});
  NeuralService service(1, 2);
  auto running = service.submit(model, {{"state_in", floats({0, 0})}});
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!running->started() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  expect(running->started() && !running->completion()->ready(),
         "Native cancellation workload did not start");
  auto queued = service.submit(model, {{"state_in", floats({0, 0})}});
  queued->cancel();
  expect(queued->completion()->ready() && !queued->result(),
         "Queued cancellation did not settle");
  rejects([&] { service.submit(model, {{"state_in", floats({0, 0})}}); });
  running->cancel();
  expect(running->completion()->ready() && !running->result(),
         "Running cancellation did not settle");
  const auto started = std::chrono::steady_clock::now();
  service.shutdown();
  expect(std::chrono::steady_clock::now() - started < std::chrono::seconds(5),
         "Native cancellation did not drain workers");
}
void assetPreparationAndPublication() {
  auto service = std::make_shared<NeuralService>();
  const auto loader = createModelAssetLoader(service);
  demi::AssetManifest manifest;
  manifest.id = "asset://test/neural";
  manifest.type = "NeuralModel";
  manifest.sourcePath = fixture("recurrent.onnx");
  manifest.settingsJson = R"({"provider":"cpu"})";
  std::atomic_bool cancelled = false;
  std::string error;
  const auto prepared = loader->readAndDecode(manifest, cancelled, error);
  expect(prepared && !service->model(manifest.id), error);
  {
    StderrCapture warnings;
    expect(loader->upload(manifest, *prepared, error) &&
               service->model(manifest.id),
           error);
    expect(warnings.text().empty(),
           "An explicitly requested CPU model emitted a fallback warning");
  }
  auto held = service->model(manifest.id);
  loader->unload(manifest.id);
  expect(!service->model(manifest.id) && held,
         "Asset unload destroyed held session ownership");
  cancelled.store(true);
  expect(!loader->readAndDecode(manifest, cancelled, error),
         "Cancelled model preparation succeeded");
}
void fallbackWarningIsLoadScoped() {
  auto service = std::make_shared<NeuralService>();
  const auto loader = createModelAssetLoader(service);
  demi::AssetManifest manifest;
  manifest.id = "asset://test/fallback-policy";
  manifest.type = "NeuralModel";
  manifest.sourcePath = fixture("recurrent.onnx");
  const auto impossibleDevice = std::to_string(std::numeric_limits<int>::max());
  manifest.settingsJson =
      "{\"provider\":\"cuda\",\"device_id\":" + impossibleDevice +
      ",\"allow_cpu_fallback\":true}";
  std::atomic_bool cancelled = false;
  std::string error;
  const auto prepared = loader->readAndDecode(manifest, cancelled, error);
  expect(prepared.has_value(), error);
  {
    StderrCapture warnings;
    expect(loader->upload(manifest, *prepared, error), error);
    const auto model = service->model(manifest.id);
    expect(model != nullptr, "Fallback model was not published");
    const auto initial = model->executionInfo();
    expect(initial.requested_provider == "cuda" &&
               initial.actual_provider == "cpu" && initial.cpu_fallback &&
               !initial.fallback_reason.empty(),
           "An impossible GPU device did not produce a diagnosed CPU fallback");
    const auto warning = warnings.text();
    expect(warning.find(manifest.id) != std::string::npos &&
               warning.find("requested cuda") != std::string::npos &&
               warning.find("selected cpu") != std::string::npos &&
               warning.find(initial.fallback_reason) != std::string::npos,
           "Fallback warning omitted asset, requested/selected provider or "
           "reason");
    const auto marker = warning.find("[demi] [neural]");
    expect(marker != std::string::npos &&
               warning.find("[demi] [neural]", marker + 1) == std::string::npos,
           "One model publication emitted multiple fallback warnings");
    for (int frame = 0; frame < 4; ++frame) {
      const auto outputs =
          await(service->submit(model, {{"observation", floats({1, 2})},
                                        {"state_in", floats({3, 4})}}));
      values(outputs.at("action"), {4, 6});
      const auto &current = model->executionInfo();
      expect(current.requested_provider == initial.requested_provider &&
                 current.actual_provider == initial.actual_provider &&
                 current.cpu_fallback == initial.cpu_fallback &&
                 current.fallback_reason == initial.fallback_reason,
             "Inference changed the load-time execution provider decision");
      expect(warnings.text() == warning,
             "Inference repeated a model-load fallback warning");
    }
  }
  loader->unload(manifest.id);
  manifest.settingsJson =
      "{\"provider\":\"cuda\",\"device_id\":" + impossibleDevice +
      ",\"allow_cpu_fallback\":false}";
  expect(!loader->readAndDecode(manifest, cancelled, error) && !error.empty(),
         "An impossible GPU device was accepted with CPU fallback disabled");
}
} // namespace
int main() {
  try {
    tensorContracts();
    typedOutputsAndInvalidModels();
    recurrentStatesAndDeviceOwnership();
    deviceTensorAcrossModels();
    cancellationAndQueueAdmission();
    assetPreparationAndPublication();
    fallbackWarningIsLoadScoped();
    std::cout << "Typed inference, recurrent state, ownership, cancellation "
                 "and asset publication passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
