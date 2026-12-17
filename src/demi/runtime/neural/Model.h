#pragma once
#include "demi/runtime/neural/Tensor.h"

namespace demi::runtime::neural {
namespace detail {
struct RunState;
}
class NeuralService;
[[nodiscard]] std::string canonicalProvider(std::string_view name);
struct ModelOptions {
  std::string provider = "auto";
  int device_id = 0;
  bool allow_cpu_fallback = true;
};
// Provider selection is fixed at load. GPU compute can use host I/O when a
// provider does not expose supported resident-tensor transfers.
struct ExecutionInfo {
  std::string requested_provider;
  std::string actual_provider;
  bool cpu_fallback = false;
  std::string fallback_reason;
  bool resident_tensors = false;
  std::string transfer_reason;
};
struct TensorSpec {
  std::string name;
  DType dtype;
  // -1 denotes a dynamic dimension; submitted tensors always use concrete
  // sizes.
  std::vector<std::int64_t> shape;
  std::vector<std::string> symbols;
};
struct ModelSignature {
  std::vector<TensorSpec> inputs;
  std::vector<TensorSpec> outputs;
};

class Model : public std::enable_shared_from_this<Model> {
public:
  [[nodiscard]] static std::shared_ptr<Model>
  load(std::span<const std::uint8_t> embeddedOnnx, ModelOptions options = {});
  ~Model();
  [[nodiscard]] const ModelSignature &signature() const;
  [[nodiscard]] std::size_t sourceBytes() const;
  [[nodiscard]] const ExecutionInfo &executionInfo() const;
  [[nodiscard]] Tensor upload(const Tensor &hostTensor) const;

private:
  struct Impl;
  explicit Model(std::unique_ptr<Impl> impl);
  [[nodiscard]] TensorMap execute(const TensorMap &inputs,
                                  const std::vector<std::string> &outputs,
                                  detail::RunState &run) const;
  std::unique_ptr<Impl> impl_;
  friend class NeuralService;
};
} // namespace demi::runtime::neural
