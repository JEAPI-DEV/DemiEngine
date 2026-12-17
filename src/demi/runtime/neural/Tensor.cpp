#include "demi/runtime/neural/Tensor.h"
#include "demi/runtime/neural/NeuralBackend.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace demi::runtime::neural {
std::string_view dtypeName(DType type) {
  switch (type) {
  case DType::Float32:
    return "float32";
  case DType::Int64:
    return "int64";
  case DType::UInt8:
    return "uint8";
  case DType::Bool:
    return "bool";
  }
  throw std::invalid_argument("Unsupported neural tensor dtype");
}
DType parseDType(std::string_view name) {
  for (const auto type :
       {DType::Float32, DType::Int64, DType::UInt8, DType::Bool}) {
    if (dtypeName(type) == name) {
      return type;
    }
  }
  throw std::invalid_argument("Unsupported neural tensor dtype: " +
                              std::string(name));
}
std::size_t dtypeSize(DType type) {
  switch (type) {
  case DType::Float32:
    return sizeof(float);
  case DType::Int64:
    return sizeof(std::int64_t);
  case DType::UInt8:
  case DType::Bool:
    return 1;
  }
  throw std::invalid_argument("Unsupported neural tensor dtype");
}
Tensor::Tensor(std::shared_ptr<const detail::TensorStorage> storage)
    : storage_(std::move(storage)) {}
std::size_t checkedTensorBytes(DType type,
                               std::span<const std::int64_t> shape) {
  const auto width = dtypeSize(type);
  if (std::ranges::any_of(shape, [](auto size) { return size < 0; })) {
    throw std::invalid_argument(
        "Tensor dimensions must be concrete nonnegative integers");
  }
  std::size_t count = 1;
  const bool empty = std::ranges::find(shape, 0) != shape.end();
  if (empty) {
    count = 0;
  } else {
    for (const auto dimension : shape) {
      if (static_cast<std::uint64_t>(dimension) >
          std::numeric_limits<std::size_t>::max() / count) {
        throw std::invalid_argument("Tensor shape element count overflows");
      }
      count *= static_cast<std::size_t>(dimension);
    }
  }
  if (count > MaximumTensorBytes / width) {
    throw std::invalid_argument("Tensor exceeds the 64 MiB byte limit");
  }
  return count * width;
}
Tensor Tensor::fromBytes(DType type, std::vector<std::int64_t> shape,
                         std::vector<std::uint8_t> bytes) {
  if (bytes.size() != checkedTensorBytes(type, shape)) {
    throw std::invalid_argument(
        "Tensor byte count does not match dtype and shape");
  }
  if (type == DType::Bool &&
      std::ranges::any_of(bytes, [](auto value) { return value > 1; })) {
    throw std::invalid_argument("Boolean tensor bytes must be zero or one");
  }
  auto storage = std::make_shared<detail::TensorStorage>();
  storage->dtype = type;
  storage->shape = std::move(shape);
  storage->byteCount = bytes.size();
  storage->host = std::move(bytes);
  return Tensor(std::move(storage));
}

DType Tensor::dtype() const { return storage_->dtype; }
const std::vector<std::int64_t> &Tensor::shape() const {
  return storage_->shape;
}
std::span<const std::uint8_t> Tensor::bytes() const {
  if (storage_->device.provider != "cpu") {
    throw std::logic_error(
        "Device tensor requires explicit readback before byte access");
  }
  return storage_->host;
}
std::size_t Tensor::elementCount() const {
  return byteCount() / dtypeSize(storage_->dtype);
}
std::size_t Tensor::byteCount() const { return storage_->byteCount; }
MemoryDevice Tensor::device() const { return storage_->device; }
Tensor Tensor::readback() const {
  if (storage_->device.provider == "cpu") {
    return *this;
  }
  std::vector<std::uint8_t> bytes(byteCount());
  const auto memory =
      Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  auto destination = Ort::Value::CreateTensor(
      memory, bytes.data(), bytes.size(), shape().data(), shape().size(),
      detail::nativeType(dtype()));
  detail::copyTensor(storage_->value, destination, storage_->device,
                     MemoryDevice{}, byteCount(), *storage_->transfer);
  return fromBytes(dtype(), shape(), std::move(bytes));
}
} // namespace demi::runtime::neural
