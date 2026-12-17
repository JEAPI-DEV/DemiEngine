#include "demi/runtime/neural/NeuralService.h"
#include "demi/runtime/concurrency/JobSystem.h"
#include "demi/runtime/neural/NeuralBackend.h"
#include "demi/runtime/profiling/RuntimeProfiler.h"

#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace demi::runtime::neural {
struct InferenceOperation::State {
  mutable std::mutex mutex;
  std::shared_ptr<AsyncCompletion> completion =
      std::make_shared<AsyncCompletion>();
  std::shared_ptr<std::atomic<std::uint64_t>> generation;
  detail::RunState run;
  RequestTag tag;
  std::optional<TensorMap> outputs;
  std::string error;
  std::chrono::steady_clock::time_point submitted;
  InferenceTiming timing;
  bool settled = false;
  std::atomic_bool started = false;

  void settle(std::optional<TensorMap> value, std::string failure) {
    {
      std::scoped_lock lock(mutex);
      if (settled) {
        return;
      }
      if (generation->load() != tag.epoch) {
        failure = "stale_epoch";
        value.reset();
      } else if (run.cancelled.load()) {
        failure = "cancelled";
        value.reset();
      }
      outputs = std::move(value);
      error = std::move(failure);
      settled = true;
    }
    completion->complete();
  }
};
InferenceOperation::InferenceOperation(std::shared_ptr<State> state)
    : state_(std::move(state)) {}
std::shared_ptr<AsyncCompletion> InferenceOperation::completion() const {
  return state_->completion;
}
std::optional<TensorMap> InferenceOperation::result() const {
  std::scoped_lock lock(state_->mutex);
  return state_->generation->load() == state_->tag.epoch ? state_->outputs
                                                         : std::nullopt;
}
std::string InferenceOperation::error() const {
  std::scoped_lock lock(state_->mutex);
  return state_->generation->load() == state_->tag.epoch ? state_->error
                                                         : "stale_epoch";
}
RequestTag InferenceOperation::tag() const { return state_->tag; }
bool InferenceOperation::started() const { return state_->started.load(); }
InferenceTiming InferenceOperation::timing() const {
  std::scoped_lock lock(state_->mutex);
  return state_->timing;
}
void InferenceOperation::cancel() {
  {
    std::scoped_lock lock(state_->mutex);
    if (state_->settled) {
      return;
    }
    state_->run.cancel();
    state_->settled = true;
    state_->error = "cancelled";
  }
  state_->completion->complete();
}
struct NeuralService::Impl {
  mutable std::mutex mutex;
  std::shared_ptr<std::atomic<std::uint64_t>> generation =
      std::make_shared<std::atomic<std::uint64_t>>(1);
  std::unordered_map<std::string, std::shared_ptr<Model>> models;
  // Holds physical queued/executing jobs even after logical cancellation, so
  // repeatedly cancelling cannot bypass admission or grow the queue unbounded.
  std::unordered_map<std::uint64_t, std::shared_ptr<InferenceOperation>>
      operations;
  std::unique_ptr<JobSystem> workers;
  std::size_t workerCount;
  std::size_t maximumPending;
  std::uint64_t nextId = 1;
  bool stopping = false;
};
NeuralService::NeuralService(std::size_t workers, std::size_t maximumPending)
    : impl_(std::make_unique<Impl>()) {
  if (workers == 0 || maximumPending == 0) {
    throw std::invalid_argument(
        "Inference workers and queue capacity must be positive");
  }
  impl_->workerCount = workers;
  impl_->maximumPending = maximumPending;
}
NeuralService::~NeuralService() { shutdown(); }
void NeuralService::publish(std::string assetId, std::shared_ptr<Model> model) {
  if (!assetId.starts_with("asset://") || !model) {
    throw std::invalid_argument(
        "Inference publication needs a stable asset ID and prepared model");
  }
  std::scoped_lock lock(impl_->mutex);
  if (impl_->stopping) {
    throw std::runtime_error("Inference service is shut down");
  }
  impl_->models.insert_or_assign(std::move(assetId), std::move(model));
}
void NeuralService::unload(std::string_view assetId) {
  std::scoped_lock lock(impl_->mutex);
  impl_->models.erase(std::string(assetId));
}
std::shared_ptr<Model> NeuralService::model(std::string_view assetId) const {
  std::scoped_lock lock(impl_->mutex);
  const auto found = impl_->models.find(std::string(assetId));
  return found == impl_->models.end() ? nullptr : found->second;
}
std::uint64_t NeuralService::epoch() const { return impl_->generation->load(); }
std::shared_ptr<InferenceOperation>
NeuralService::submit(std::shared_ptr<Model> model, TensorMap inputs,
                      std::vector<std::string> outputs, RequestTag tag) {
  ProfileScope submitScope("Neural.submit");
  if (!model) {
    throw std::invalid_argument("Inference requires a loaded model");
  }
  std::size_t bytes = 0;
  for (const auto &[name, tensor] : inputs) {
    if (tensor.byteCount() > MaximumTensorBytes - bytes) {
      throw std::invalid_argument(
          "Inference inputs exceed the 64 MiB aggregate limit");
    }
    bytes += tensor.byteCount();
  }
  auto state = std::make_shared<InferenceOperation::State>();
  state->submitted = std::chrono::steady_clock::now();
  state->generation = impl_->generation;
  auto operation =
      std::shared_ptr<InferenceOperation>(new InferenceOperation(state));
  std::scoped_lock lock(impl_->mutex);
  if (impl_->stopping) {
    throw std::runtime_error("Inference service is shut down");
  }
  if (impl_->operations.size() >= impl_->maximumPending) {
    throw std::runtime_error("Inference queue is full");
  }
  if (tag.epoch == 0) {
    tag.epoch = epoch();
  } else if (tag.epoch != epoch()) {
    throw std::invalid_argument("Inference request epoch is stale");
  }
  state->tag = std::move(tag);
  if (!impl_->workers) {
    // Dedicated inference workers own backend compute calls; this pool is never
    // shared with terrain, gameplay Lua, world mutation or bgfx submission.
    impl_->workers = std::make_unique<JobSystem>(impl_->workerCount);
  }
  const auto id = impl_->nextId++;
  impl_->operations.emplace(id, operation);
  RuntimeProfiler::setGauge("Neural.pending_at_submit",
                            static_cast<double>(impl_->operations.size()));
  try {
    static_cast<void>(impl_->workers->submit(
        [owner = impl_.get(), id, state, model = std::move(model),
         inputs = std::move(inputs), outputs = std::move(outputs)] {
          const auto started = std::chrono::steady_clock::now();
          state->started.store(true);
          std::optional<TensorMap> result;
          std::string error;
          try {
            if (!state->run.cancelled.load()) {
              result = model->execute(inputs, outputs, state->run);
            }
          } catch (const std::exception &failure) {
            error = failure.what();
          } catch (...) {
            error = "Inference native execution failed";
          }
          {
            const auto finished = std::chrono::steady_clock::now();
            std::scoped_lock lock(state->mutex);
            state->timing.queueMilliseconds =
                std::chrono::duration<double, std::milli>(started -
                                                          state->submitted)
                    .count();
            state->timing.executionMilliseconds =
                std::chrono::duration<double, std::milli>(finished - started)
                    .count();
            state->timing.executionComplete = true;
          }
          {
            std::scoped_lock lock(owner->mutex);
            owner->operations.erase(id);
          }
          state->settle(std::move(result), std::move(error));
        }));
  } catch (...) {
    impl_->operations.erase(id);
    throw;
  }
  return operation;
}
void NeuralService::invalidate() {
  std::vector<std::shared_ptr<InferenceOperation>> operations;
  {
    std::scoped_lock lock(impl_->mutex);
    if (impl_->stopping) {
      return;
    }
    const auto current = epoch();
    if (current == std::numeric_limits<std::uint64_t>::max()) {
      throw std::runtime_error("Inference epoch exhausted");
    }
    impl_->generation->store(current + 1);
    for (const auto &[id, operation] : impl_->operations) {
      operations.push_back(operation);
    }
  }
  for (const auto &operation : operations) {
    operation->cancel();
  }
}
void NeuralService::shutdown() {
  std::vector<std::shared_ptr<InferenceOperation>> operations;
  std::unique_ptr<JobSystem> workers;
  {
    std::scoped_lock lock(impl_->mutex);
    if (impl_->stopping) {
      return;
    }
    impl_->stopping = true;
    impl_->generation->store(0);
    workers = std::move(impl_->workers);
    for (const auto &[id, operation] : impl_->operations) {
      operations.push_back(operation);
    }
    impl_->models.clear();
  }
  for (const auto &operation : operations) {
    operation->cancel();
  }
  if (workers) {
    workers->shutdown();
  }
}
} // namespace demi::runtime::neural
