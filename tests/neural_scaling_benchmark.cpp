#include "demi/runtime/neural/NeuralService.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace demi::runtime::neural;
using Clock = std::chrono::steady_clock;

namespace {
double milliseconds(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start)
      .count();
}
std::size_t residentKilobytes() {
  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.starts_with("VmRSS:")) {
      std::istringstream value(line.substr(6));
      std::size_t kilobytes = 0;
      value >> kilobytes;
      return kilobytes;
    }
  }
  return 0;
}
Tensor zeros(std::vector<std::int64_t> shape) {
  const auto count = checkedTensorBytes(DType::Float32, shape);
  return Tensor::fromBytes(DType::Float32, std::move(shape),
                           std::vector<std::uint8_t>(count));
}
void report(std::string_view name, std::vector<double> samples) {
  std::ranges::sort(samples);
  auto percentile = [&](double fraction) {
    return samples[std::min(
        samples.size() - 1,
        static_cast<std::size_t>(fraction * samples.size()))];
  };
  std::cout << name << ',' << percentile(.5) << ',' << percentile(.95) << ','
            << percentile(.99) << ',' << samples.back() << '\n';
}
void run(const std::shared_ptr<Model> &model, int agents, bool batch) {
  NeuralService service(2, 64);
  const int requests = batch ? 1 : agents;
  const int rows = batch ? agents : 1;
  auto image = model->upload(zeros({rows, 3, 64, 64}));
  std::int64_t stateWidth = 0;
  for (const auto &input : model->signature().inputs) {
    if (input.name == "state_in" && input.shape.size() == 2) {
      stateWidth = input.shape[1];
    }
  }
  if (stateWidth <= 0) {
    throw std::runtime_error(
        "The scaling model needs a concrete state_in width");
  }
  std::vector<Tensor> states(requests,
                             model->upload(zeros({rows, stateWidth})));
  std::vector<double> submitTimes;
  std::vector<double> completionTimes;
  std::vector<double> actionReads;
  std::vector<double> queueTimes;
  std::vector<double> executeTimes;
  std::cout << "case," << agents << ',' << (batch ? "batch" : "individual")
            << '\n';
  for (int iteration = 0; iteration < 220; ++iteration) {
    std::vector<std::shared_ptr<InferenceOperation>> operations;
    const auto start = Clock::now();
    for (int index = 0; index < requests; ++index) {
      operations.push_back(service.submit(
          model, {{"observation", image}, {"state_in", states[index]}}));
    }
    const auto submit = milliseconds(start);
    for (int index = 0; index < requests; ++index) {
      const auto &operation = operations[index];
      if (operation->completion()->wait({}, std::chrono::seconds(30)) !=
          demi::runtime::AsyncWaitResult::Ready) {
        throw std::runtime_error("Timed out waiting for inference");
      }
      auto outputs = operation->result();
      if (!outputs) {
        throw std::runtime_error(operation->error());
      }
      states[index] = outputs->at("state_out");
      if (iteration >= 20) {
        const auto timing = operation->timing();
        queueTimes.push_back(timing.queueMilliseconds);
        executeTimes.push_back(timing.executionMilliseconds);
      }
    }
    const auto complete = milliseconds(start);
    const auto readStart = Clock::now();
    for (const auto &operation : operations) {
      const auto action = operation->result()->at("action").readback();
      if (action.byteCount() !=
          static_cast<std::size_t>(rows * 8 * sizeof(float))) {
        throw std::runtime_error("Unexpected action shape");
      }
    }
    const auto read = milliseconds(readStart);
    if (iteration == 0) {
      std::cout << "cold_submit_ms," << submit << ",cold_complete_ms,"
                << complete << '\n';
    }
    if (iteration == 19 || iteration == 219) {
      std::cout << "rss_kib_round_" << iteration << "," << residentKilobytes()
                << '\n';
    }
    if (iteration >= 20) {
      submitTimes.push_back(submit);
      completionTimes.push_back(complete);
      actionReads.push_back(read);
    }
  }
  report("submit_ms", submitTimes);
  report("request_queue_ms", queueTimes);
  report("request_execution_ms", executeTimes);
  report("all_gpu_completed_ms", completionTimes);
  report("explicit_action_readback_ms", actionReads);
}
} // namespace
int main(int argc, char **argv) {
  try {
    if (argc != 2) {
      throw std::runtime_error(
          "Usage: demi-neural-scaling-benchmark model.onnx");
    }
    std::ifstream file(argv[1], std::ios::binary);
    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    const auto loadStart = Clock::now();
    auto model = Model::load(bytes, {"cuda", 0, false});
    std::cout << "model_bytes," << model->sourceBytes() << ",load_ms,"
              << milliseconds(loadStart) << ",provider,"
              << model->executionInfo().actual_provider << '\n';
    std::cout << "metric,p50,p95,p99,max; milliseconds; 20 warmup + 200 "
                 "samples; no camera/rendering/training\n";
    for (const int agents : {1, 8, 32, 64}) {
      run(model, agents, false);
      run(model, agents, true);
    }
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
