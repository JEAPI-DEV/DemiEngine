#pragma once
#include "demi/runtime/neural/Tensor.h"
#include <atomic>
#include <onnxruntime_cxx_api.h>

namespace demi::runtime::neural::detail {
Ort::Env &environment();
ONNXTensorElementDataType nativeType(DType type);
DType dtype(ONNXTensorElementDataType type);
Ort::Value hostValue(const Tensor &tensor);
enum class TransferMethod { Probe, Ort, Cuda };
struct TransferPlan {
  std::atomic<TransferMethod> upload = TransferMethod::Probe;
  std::atomic<TransferMethod> readback = TransferMethod::Probe;
};
void copyTensor(const Ort::Value &source, Ort::Value &destination,
                const MemoryDevice &sourceDevice,
                const MemoryDevice &destinationDevice, std::size_t bytes,
                TransferPlan &plan);
struct TensorStorage {
  DType dtype;
  std::vector<std::int64_t> shape;
  std::vector<std::uint8_t> host;
  std::size_t byteCount = 0;
  MemoryDevice device;
  // Release native storage before the session/allocator that owns it.
  std::shared_ptr<const Model> owner;
  std::shared_ptr<const Model> allocationOwner;
  std::shared_ptr<TransferPlan> transfer;
  // Allocator-created Ort values retain the allocator interface until freed.
  std::shared_ptr<Ort::Allocator> allocator;
  Ort::Value value{nullptr};
};
struct RunState {
  Ort::RunOptions options;
  std::atomic_bool cancelled = false;
  void cancel() noexcept {
    cancelled.store(true);
    if (auto *status = Ort::GetApi().RunOptionsSetTerminate(options)) {
      Ort::GetApi().ReleaseStatus(status);
    }
  }
};
} // namespace demi::runtime::neural::detail
