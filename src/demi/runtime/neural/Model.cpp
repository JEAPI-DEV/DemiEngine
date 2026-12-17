#include "demi/runtime/neural/Model.h"
#include "demi/runtime/neural/NeuralBackend.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <limits>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace demi::runtime::neural {
std::string canonicalProvider(std::string_view requested) {
  std::string name(requested);
  std::ranges::transform(name, name.begin(), [](unsigned char value) {
    return char(std::tolower(value));
  });
  if (name == "cudaexecutionprovider") {
    return "cuda";
  }
  if (name == "cpuexecutionprovider") {
    return "cpu";
  }
  if (name == "migraphxexecutionprovider") {
    return "migraphx";
  }
  if (name == "openvinoexecutionprovider") {
    return "openvino";
  }
  if (name == "auto" || name == "cuda" || name == "cpu" || name == "migraphx" ||
      name == "openvino") {
    return name;
  }
  throw std::invalid_argument("Unsupported inference provider: " + name);
}
namespace {
using detail::dtype;
using detail::nativeType;

std::string nativeProvider(const std::string &provider) {
  if (provider == "cuda") {
    return "CUDAExecutionProvider";
  }
  if (provider == "migraphx") {
    return "MIGraphXExecutionProvider";
  }
  if (provider == "openvino") {
    return "OpenVINOExecutionProvider";
  }
  return "CPUExecutionProvider";
}
void appendProvider(Ort::SessionOptions &options, const std::string &provider,
                    int device) {
  if (provider == "cuda") {
    OrtCUDAProviderOptions cuda;
    cuda.device_id = device;
    options.AppendExecutionProvider_CUDA(cuda);
  } else if (provider == "migraphx") {
    OrtMIGraphXProviderOptions migraphx{};
    migraphx.device_id = device;
    migraphx.migraphx_mem_limit = std::numeric_limits<std::size_t>::max();
    options.AppendExecutionProvider_MIGraphX(migraphx);
  } else if (provider == "openvino") {
    options.AppendExecutionProvider_OpenVINO_V2(
        {{"device_type", "GPU." + std::to_string(device)}});
  }
}

TensorSpec specification(Ort::Session &session, std::size_t index, bool input) {
  Ort::AllocatorWithDefaultOptions allocator;
  const auto name = input ? session.GetInputNameAllocated(index, allocator)
                          : session.GetOutputNameAllocated(index, allocator);
  const auto info = input ? session.GetInputTypeInfo(index)
                          : session.GetOutputTypeInfo(index);
  if (info.GetONNXType() != ONNX_TYPE_TENSOR) {
    throw std::invalid_argument(
        "Only dense ONNX tensor inputs and outputs are supported");
  }
  const auto tensor = info.GetTensorTypeAndShapeInfo();
  TensorSpec result{.name = name.get(),
                    .dtype = dtype(tensor.GetElementType()),
                    .shape = tensor.GetShape(),
                    .symbols = {}};
  std::vector<const char *> symbols(result.shape.size(), nullptr);
  tensor.GetSymbolicDimensions(symbols.data(), symbols.size());
  for (const auto *symbol : symbols) {
    result.symbols.emplace_back(symbol ? symbol : "");
  }
  if (std::ranges::none_of(result.shape, [](auto size) { return size < 0; })) {
    static_cast<void>(checkedTensorBytes(result.dtype, result.shape));
  }
  return result;
}
void validate(const ModelSignature &signature, const TensorMap &inputs) {
  if (inputs.size() != signature.inputs.size()) {
    throw std::invalid_argument(
        "Inference input names do not match the model signature");
  }
  std::unordered_map<std::string, std::int64_t> symbols;
  for (const auto &spec : signature.inputs) {
    const auto found = inputs.find(spec.name);
    if (found == inputs.end()) {
      throw std::invalid_argument("Missing inference input: " + spec.name);
    }
    const auto &tensor = found->second;
    if (tensor.dtype() != spec.dtype ||
        tensor.shape().size() != spec.shape.size()) {
      throw std::invalid_argument("Inference input dtype or rank mismatch: " +
                                  spec.name);
    }
    for (std::size_t index = 0; index < spec.shape.size(); ++index) {
      const auto size = tensor.shape()[index];
      if (spec.shape[index] >= 0 && spec.shape[index] != size) {
        throw std::invalid_argument("Inference input dimension mismatch: " +
                                    spec.name);
      }
      if (!spec.symbols[index].empty()) {
        const auto [value, inserted] =
            symbols.emplace(spec.symbols[index], size);
        if (!inserted && value->second != size) {
          throw std::invalid_argument(
              "Inference symbolic dimensions disagree: " + spec.symbols[index]);
        }
      }
    }
  }
}
} // namespace

struct Model::Impl {
  Ort::Session session{nullptr};
  ModelSignature signature;
  ExecutionInfo execution;
  Ort::MemoryInfo memory =
      Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  MemoryDevice device;
  std::shared_ptr<detail::TransferPlan> transfer =
      std::make_shared<detail::TransferPlan>();
  std::size_t bytes = 0;
};
Model::Model(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Model::~Model() = default;
std::shared_ptr<Model> Model::load(std::span<const std::uint8_t> bytes,
                                   ModelOptions requested) {
  if (bytes.empty() || bytes.size() > MaximumTensorBytes) {
    throw std::invalid_argument(
        "Embedded ONNX model must be nonempty and at most 64 MiB");
  }
  if (requested.device_id < 0) {
    throw std::invalid_argument("Inference device_id must be nonnegative");
  }
  const auto preference = canonicalProvider(requested.provider);
  static const auto available = Ort::GetAvailableProviders();
  const auto create = [&](const std::string &provider, bool fallback,
                          const std::string &reason) {
    auto impl = std::make_unique<Impl>();
    Ort::SessionOptions options;
    options.SetIntraOpNumThreads(1);
    options.SetInterOpNumThreads(1);
    options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
    options.AddConfigEntry("session.load_model_format", "ONNX");
    options.AddConfigEntry("session.intra_op.allow_spinning", "0");
    options.AddConfigEntry("session.inter_op.allow_spinning", "0");
    if (provider != "cpu") {
      appendProvider(options, provider, requested.device_id);
      options.AddConfigEntry("session.disable_cpu_ep_fallback",
                             fallback ? "0" : "1");
    }
    // Memory loading supplies no filesystem base path for external weights.
    impl->session = Ort::Session(detail::environment(), bytes.data(),
                                 bytes.size(), options);
    impl->execution.requested_provider = requested.provider;
    impl->execution.actual_provider = provider;
    impl->execution.cpu_fallback = fallback;
    impl->execution.fallback_reason = reason;
    for (std::size_t index = 0; index < impl->session.GetInputCount();
         ++index) {
      impl->signature.inputs.push_back(
          specification(impl->session, index, true));
    }
    for (std::size_t index = 0; index < impl->session.GetOutputCount();
         ++index) {
      impl->signature.outputs.push_back(
          specification(impl->session, index, false));
    }
    if (provider == "cuda") {
      impl->memory = Ort::MemoryInfo("Cuda", OrtDeviceAllocator,
                                     requested.device_id, OrtMemTypeDefault);
      impl->device = {provider, requested.device_id};
    } else if (provider != "cpu") {
      for (const auto &memory : impl->session.GetMemoryInfoForOutputs()) {
        if (memory.GetDeviceType() != OrtMemoryInfoDeviceType_CPU) {
          impl->memory = Ort::MemoryInfo(
              memory.GetAllocatorName().c_str(), memory.GetAllocatorType(),
              memory.GetDeviceId(), memory.GetMemoryType());
          impl->device = {provider, memory.GetDeviceId()};
          break;
        }
      }
    }
    impl->bytes = bytes.size();
    auto model = std::shared_ptr<Model>(new Model(std::move(impl)));
    if (model->impl_->device.provider != "cpu") {
      // Verify the configured distribution supports both transfer directions
      // before publishing a device-resident model to gameplay.
      try {
        const auto probe = Tensor::fromBytes(DType::UInt8, {1}, {37});
        if (model->upload(probe).readback().bytes()[0] != 37) {
          throw std::runtime_error(
              "Inference device transfer verification failed");
        }
        model->impl_->execution.resident_tensors = true;
      } catch (const std::exception &error) {
        // Device compute remains useful even if this EP exposes no portable
        // tensor transfer implementation. Host I/O is reported, never
        // disguised.
        model->impl_->execution.transfer_reason = error.what();
        model->impl_->memory =
            Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        model->impl_->device = {};
      }
    }
    if (provider != "cpu" && !model->impl_->execution.resident_tensors &&
        model->impl_->execution.transfer_reason.empty()) {
      model->impl_->execution.transfer_reason =
          "Provider uses host-backed tensor I/O";
    }
    return model;
  };
  std::string reason;
  std::vector<std::string> candidates;
  if (preference == "auto") {
    candidates = {"cuda", "migraphx", "openvino"};
  } else if (preference != "cpu") {
    candidates.push_back(preference);
  }
  for (const auto &provider : candidates) {
    if (std::ranges::find(available, nativeProvider(provider)) ==
        available.end()) {
      if (preference != "auto") {
        reason = "Requested provider is not installed: " + provider;
      }
      continue;
    }
    try {
      return create(provider, false, {});
    } catch (const std::exception &error) {
      reason = provider + ": " + error.what();
    }
    if (requested.allow_cpu_fallback) {
      try {
        return create(provider, true, reason);
      } catch (const std::exception &error) {
        reason = provider + ": " + error.what();
      }
    }
  }
  if (preference != "cpu" && !requested.allow_cpu_fallback) {
    throw std::runtime_error(
        reason.empty() ? "No requested GPU inference provider is available"
                       : reason);
  }
  if (preference != "cpu" && reason.empty()) {
    reason = "No supported GPU provider is available; using CPU";
  }
  try {
    return create("cpu", preference != "cpu", reason);
  } catch (const std::exception &error) {
    throw std::invalid_argument(
        std::string("Cannot load embedded ONNX model (external weights "
                    "unsupported): ") +
        error.what());
  }
}
const ModelSignature &Model::signature() const { return impl_->signature; }
std::size_t Model::sourceBytes() const { return impl_->bytes; }
const ExecutionInfo &Model::executionInfo() const { return impl_->execution; }
Tensor Model::upload(const Tensor &tensor) const {
  if (tensor.device() == impl_->device) {
    return tensor;
  }
  const auto host = tensor.readback();
  if (impl_->device.provider == "cpu") {
    return host;
  }
  auto allocator =
      std::make_shared<Ort::Allocator>(impl_->session, impl_->memory);
  auto value =
      Ort::Value::CreateTensor(*allocator, host.shape().data(),
                               host.shape().size(), nativeType(host.dtype()));
  auto source = detail::hostValue(host);
  detail::copyTensor(source, value, {}, impl_->device, host.byteCount(),
                     *impl_->transfer);
  auto storage = std::make_shared<detail::TensorStorage>();
  storage->dtype = host.dtype();
  storage->shape = host.shape();
  storage->byteCount = host.byteCount();
  storage->device = impl_->device;
  storage->owner = shared_from_this();
  storage->transfer = impl_->transfer;
  storage->allocator = std::move(allocator);
  storage->value = std::move(value);
  return Tensor(std::move(storage));
}
TensorMap Model::execute(const TensorMap &inputs,
                         const std::vector<std::string> &selected,
                         detail::RunState &run) const {
  validate(impl_->signature, inputs);
  if (run.cancelled.load()) {
    throw std::runtime_error("cancelled");
  }
  Ort::IoBinding binding(impl_->session);
  std::vector<Tensor> retained;
  std::vector<Ort::Value> hostValues;
  std::vector<std::shared_ptr<const detail::TensorStorage>> deviceInputs;
  retained.reserve(inputs.size());
  hostValues.reserve(inputs.size());
  for (const auto &spec : impl_->signature.inputs) {
    const auto &input = inputs.at(spec.name);
    if (input.device().provider == "cpu") {
      hostValues.push_back(detail::hostValue(input));
      binding.BindInput(spec.name.c_str(), hostValues.back());
    } else if (input.device() == impl_->device) {
      binding.BindInput(spec.name.c_str(), input.storage_->value);
      deviceInputs.push_back(input.storage_);
    } else {
      retained.push_back(upload(input));
      const auto &converted = retained.back();
      if (converted.device().provider == "cpu") {
        hostValues.push_back(detail::hostValue(converted));
        binding.BindInput(spec.name.c_str(), hostValues.back());
      } else {
        binding.BindInput(spec.name.c_str(), converted.storage_->value);
        deviceInputs.push_back(converted.storage_);
      }
    }
  }
  std::vector<std::string> names = selected;
  if (names.empty()) {
    for (const auto &output : impl_->signature.outputs) {
      names.push_back(output.name);
    }
  }
  std::set<std::string> unique;
  for (const auto &name : names) {
    if (!unique.insert(name).second ||
        std::ranges::none_of(impl_->signature.outputs, [&](const auto &spec) {
          return spec.name == name;
        })) {
      throw std::invalid_argument("Unknown or duplicate inference output: " +
                                  name);
    }
    binding.BindOutput(name.c_str(), impl_->memory);
  }
  binding.SynchronizeInputs();
  impl_->session.Run(run.options, binding);
  binding.SynchronizeOutputs();
  auto values = binding.GetOutputValues();
  TensorMap outputs;
  std::size_t total = 0;
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (!values[index].IsTensor()) {
      throw std::runtime_error("Inference output is not a dense tensor");
    }
    const auto info = values[index].GetTensorTypeAndShapeInfo();
    const auto type = dtype(info.GetElementType());
    auto shape = info.GetShape();
    const auto size = checkedTensorBytes(type, shape);
    if (size > MaximumTensorBytes - total) {
      throw std::runtime_error(
          "Inference outputs exceed the 64 MiB aggregate limit");
    }
    total += size;
    if (values[index].GetTensorMemoryInfo().GetDeviceType() ==
        OrtMemoryInfoDeviceType_CPU) {
      std::vector<std::uint8_t> bytes(size);
      if (size) {
        std::memcpy(bytes.data(), values[index].GetTensorRawData(), size);
      }
      outputs.emplace(names[index], Tensor::fromBytes(type, std::move(shape),
                                                      std::move(bytes)));
    } else {
      auto storage = std::make_shared<detail::TensorStorage>();
      storage->dtype = type;
      storage->shape = std::move(shape);
      storage->byteCount = size;
      storage->device = impl_->device;
      storage->owner = shared_from_this();
      // Identity/reshape outputs may alias a buffer allocated by another model.
      // Pin its allocator session, not its input tensors or an RNN history
      // chain.
      const auto outputAddress =
          reinterpret_cast<std::uintptr_t>(values[index].GetTensorRawData());
      for (const auto &input : deviceInputs) {
        const auto inputAddress =
            reinterpret_cast<std::uintptr_t>(input->value.GetTensorRawData());
        if (size > 0 && outputAddress >= inputAddress &&
            outputAddress - inputAddress <= input->byteCount &&
            size <= input->byteCount - (outputAddress - inputAddress)) {
          storage->allocationOwner =
              input->allocationOwner ? input->allocationOwner : input->owner;
          storage->allocator = input->allocator;
          break;
        }
      }
      storage->transfer = impl_->transfer;
      storage->value = std::move(values[index]);
      outputs.emplace(names[index], Tensor(std::move(storage)));
    }
  }
  return outputs;
}
} // namespace demi::runtime::neural
