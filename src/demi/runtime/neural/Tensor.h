#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace demi::runtime::neural {
class Model;
namespace detail {
struct TensorStorage;
}
struct MemoryDevice {
  std::string provider = "cpu";
  int device_id = 0;
  bool operator==(const MemoryDevice &) const = default;
};
enum class DType { Float32, Int64, UInt8, Bool };
[[nodiscard]] std::string_view dtypeName(DType type);
[[nodiscard]] DType parseDType(std::string_view name);
[[nodiscard]] std::size_t dtypeSize(DType type);
inline constexpr std::size_t MaximumTensorBytes = 64U * 1024U * 1024U;
[[nodiscard]] std::size_t
checkedTensorBytes(DType type, std::span<const std::int64_t> shape);

// Immutable owned dense tensor. Copies share host or device storage;
// submission never borrows Lua memory.
class Tensor {
public:
  [[nodiscard]] static Tensor fromBytes(DType type,
                                        std::vector<std::int64_t> shape,
                                        std::vector<std::uint8_t> bytes);
  [[nodiscard]] DType dtype() const;
  [[nodiscard]] const std::vector<std::int64_t> &shape() const;
  [[nodiscard]] std::span<const std::uint8_t> bytes() const;
  [[nodiscard]] std::size_t elementCount() const;
  [[nodiscard]] std::size_t byteCount() const;
  [[nodiscard]] MemoryDevice device() const;
  // Explicit transfer. bytes() only exposes host memory and never reads a
  // device pointer.
  [[nodiscard]] Tensor readback() const;

private:
  explicit Tensor(std::shared_ptr<const detail::TensorStorage> storage);
  std::shared_ptr<const detail::TensorStorage> storage_;
  friend class Model;
};
using TensorMap = std::map<std::string, Tensor, std::less<>>;
} // namespace demi::runtime::neural
