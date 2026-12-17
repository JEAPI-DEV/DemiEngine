#pragma once
#include "demi/runtime/concurrency/AsyncCompletion.h"
#include "demi/runtime/neural/Model.h"

#include <optional>

namespace demi::runtime::neural {
struct RequestTag {
  std::uint64_t epoch = 0;
  std::uint64_t sequence = 0;
  std::string label;
};
// Native worker telemetry. Completion includes backend output synchronization;
// it is wall time, not a GPU timestamp or a full game-frame measurement.
struct InferenceTiming {
  double queueMilliseconds = 0.0;
  double executionMilliseconds = 0.0;
  bool executionComplete = false;
};
class InferenceOperation {
public:
  [[nodiscard]] std::shared_ptr<AsyncCompletion> completion() const;
  [[nodiscard]] std::optional<TensorMap> result() const;
  [[nodiscard]] std::string error() const;
  [[nodiscard]] RequestTag tag() const;
  [[nodiscard]] bool started() const;
  [[nodiscard]] InferenceTiming timing() const;
  void cancel();

private:
  struct State;
  explicit InferenceOperation(std::shared_ptr<State> state);
  std::shared_ptr<State> state_;
  friend class NeuralService;
};

class NeuralService {
public:
  explicit NeuralService(std::size_t workers = 2,
                         std::size_t maximumPending = 16);
  ~NeuralService();
  // Publication and lookup are safe with worker-prepared models. Existing
  // handles retain their immutable model when an asset is unloaded or replaced.
  void publish(std::string assetId, std::shared_ptr<Model> model);
  void unload(std::string_view assetId);
  [[nodiscard]] std::shared_ptr<Model> model(std::string_view assetId) const;
  [[nodiscard]] std::uint64_t epoch() const;
  [[nodiscard]] std::shared_ptr<InferenceOperation>
  submit(std::shared_ptr<Model> model, TensorMap inputs,
         std::vector<std::string> outputs = {}, RequestTag tag = {});
  // Settles old handles and suppresses old publication; retains loaded weights.
  void invalidate();
  // Cancels, joins all native work, and then releases the model store.
  void shutdown();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace demi::runtime::neural
