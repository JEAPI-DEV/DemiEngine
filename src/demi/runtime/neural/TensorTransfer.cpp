#include "demi/runtime/neural/NeuralBackend.h"

#include <cstring>
#include <stdexcept>

#if DEMI_NEURAL_CUDA_TRANSFER
#include <cuda_runtime_api.h>
#include <dlfcn.h>
#endif

namespace demi::runtime::neural::detail {
Ort::Env &environment() {
  static Ort::Env value(ORT_LOGGING_LEVEL_WARNING, "DemiInference");
  return value;
}
DType dtype(ONNXTensorElementDataType type) {
  switch (type) {
  case ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT:
    return DType::Float32;
  case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64:
    return DType::Int64;
  case ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8:
    return DType::UInt8;
  case ONNX_TENSOR_ELEMENT_DATA_TYPE_BOOL:
    return DType::Bool;
  default:
    throw std::invalid_argument("Unsupported ONNX tensor dtype; expected "
                                "float32, int64, uint8 or bool");
  }
}
ONNXTensorElementDataType nativeType(DType type) {
  switch (type) {
  case DType::Float32:
    return ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;
  case DType::Int64:
    return ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64;
  case DType::UInt8:
    return ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8;
  case DType::Bool:
    return ONNX_TENSOR_ELEMENT_DATA_TYPE_BOOL;
  }
  throw std::invalid_argument("Unsupported neural tensor dtype");
}
Ort::Value hostValue(const Tensor &tensor) {
  const auto memory =
      Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  return Ort::Value::CreateTensor(
      memory, const_cast<std::uint8_t *>(tensor.bytes().data()),
      tensor.byteCount(), tensor.shape().data(), tensor.shape().size(),
      nativeType(tensor.dtype()));
}
#if DEMI_NEURAL_CUDA_TRANSFER
namespace {
// ORT 1.23's legacy CUDA EP does not register an Env data-transfer plugin.
// This optional backend bridge calls NVIDIA's runtime copy API, never kernels.
class CudaCopies {
public:
  CudaCopies() {
    library_ = dlopen("libcudart.so.12", RTLD_NOW | RTLD_LOCAL);
    if (!library_) {
      throw std::runtime_error("CUDA tensor transfer runtime is unavailable");
    }
    copy_ =
        reinterpret_cast<decltype(&cudaMemcpy)>(dlsym(library_, "cudaMemcpy"));
    setDevice_ = reinterpret_cast<decltype(&cudaSetDevice)>(
        dlsym(library_, "cudaSetDevice"));
    getDevice_ = reinterpret_cast<decltype(&cudaGetDevice)>(
        dlsym(library_, "cudaGetDevice"));
    synchronize_ = reinterpret_cast<decltype(&cudaStreamSynchronize)>(
        dlsym(library_, "cudaStreamSynchronize"));
    errorString_ = reinterpret_cast<decltype(&cudaGetErrorString)>(
        dlsym(library_, "cudaGetErrorString"));
    if (!copy_ || !setDevice_ || !getDevice_ || !synchronize_ ||
        !errorString_) {
      dlclose(library_);
      throw std::runtime_error(
          "CUDA tensor transfer runtime has missing entry points");
    }
  }
  ~CudaCopies() { dlclose(library_); }
  void copy(void *destination, const void *source, std::size_t bytes,
            int device, cudaMemcpyKind kind) {
    int previous = 0;
    check(getDevice_(&previous));
    check(setDevice_(device));
    const auto result = copy_(destination, source, bytes, kind);
    // Pageable H2D copies may return after staging. Fence the copy stream
    // before another provider-owned compute stream can consume this immutable
    // tensor.
    const auto synchronized =
        result == cudaSuccess && kind == cudaMemcpyHostToDevice
            ? synchronize_(nullptr)
            : cudaSuccess;
    const auto restored = setDevice_(previous);
    check(result);
    check(synchronized);
    check(restored);
  }

private:
  void check(cudaError_t result) {
    if (result != cudaSuccess) {
      throw std::runtime_error(std::string("CUDA tensor transfer failed: ") +
                               errorString_(result));
    }
  }
  void *library_ = nullptr;
  decltype(&cudaMemcpy) copy_;
  decltype(&cudaSetDevice) setDevice_;
  decltype(&cudaGetDevice) getDevice_;
  decltype(&cudaGetErrorString) errorString_;
  decltype(&cudaStreamSynchronize) synchronize_;
};
} // namespace
#endif
void copyTensor(const Ort::Value &source, Ort::Value &destination,
                const MemoryDevice &sourceDevice,
                const MemoryDevice &destinationDevice, std::size_t bytes,
                TransferPlan &plan) {
  if (bytes == 0) {
    return;
  }
  if (sourceDevice.provider == "cpu" && destinationDevice.provider == "cpu") {
    std::memcpy(destination.GetTensorMutableRawData(),
                source.GetTensorRawData(), bytes);
    return;
  }
  auto &method =
      destinationDevice.provider == "cpu" ? plan.readback : plan.upload;
  std::string reason;
  if (method.load() != TransferMethod::Cuda) {
    const OrtValue *sources[]{source};
    OrtValue *destinations[]{destination};
    auto *status = Ort::GetApi().CopyTensors(environment(), sources,
                                             destinations, nullptr, 1);
    if (!status) {
      method.store(TransferMethod::Ort);
      return;
    }
    reason = Ort::GetApi().GetErrorMessage(status);
    Ort::GetApi().ReleaseStatus(status);
    if (method.load() == TransferMethod::Ort) {
      throw std::runtime_error("Tensor transfer failed: " + reason);
    }
  }
#if DEMI_NEURAL_CUDA_TRANSFER
  if ((sourceDevice.provider == "cuda" &&
       destinationDevice.provider == "cpu") ||
      (sourceDevice.provider == "cpu" &&
       destinationDevice.provider == "cuda")) {
    static CudaCopies copies;
    const bool upload = destinationDevice.provider == "cuda";
    copies.copy(destination.GetTensorMutableRawData(),
                source.GetTensorRawData(), bytes,
                upload ? destinationDevice.device_id : sourceDevice.device_id,
                upload ? cudaMemcpyHostToDevice : cudaMemcpyDeviceToHost);
    method.store(TransferMethod::Cuda);
    return;
  }
#endif
  throw std::runtime_error(
      "Tensor transfer is unsupported for these providers: " + reason);
}

} // namespace demi::runtime::neural::detail
