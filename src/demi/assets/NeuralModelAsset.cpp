#include "demi/assets/NeuralModelAsset.h"

#include <algorithm>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace demi::assets {
namespace {
using Json = nlohmann::json;

Json specifications(const std::vector<runtime::neural::TensorSpec> &specs) {
  Json result = Json::array();
  for (const auto &spec : specs) {
    result.push_back(
        {{"name", spec.name},
         {"dtype", std::string(runtime::neural::dtypeName(spec.dtype))},
         {"shape", spec.shape},
         {"symbols", spec.symbols}});
  }
  return result;
}
} // namespace

runtime::neural::ModelOptions parseNeuralModelSettings(const Json &settings) {
  if (!settings.is_object()) {
    throw std::invalid_argument("NeuralModel settings must be an object.");
  }
  for (const auto &[name, unused] : settings.items()) {
    (void)unused;
    if (name != "provider" && name != "device_id" &&
        name != "allow_cpu_fallback") {
      throw std::invalid_argument("Unknown NeuralModel setting: " + name);
    }
  }
  runtime::neural::ModelOptions options;
  if (const auto found = settings.find("provider"); found != settings.end()) {
    if (!found->is_string()) {
      throw std::invalid_argument("NeuralModel provider must be a string.");
    }
    options.provider =
        runtime::neural::canonicalProvider(found->get<std::string>());
    if (options.provider != found->get<std::string>()) {
      throw std::invalid_argument(
          "NeuralModel provider must use its canonical name: " +
          options.provider);
    }
  }
  if (const auto found = settings.find("device_id"); found != settings.end()) {
    if (!found->is_number_integer() || *found < 0 ||
        *found > std::numeric_limits<int>::max()) {
      throw std::invalid_argument(
          "NeuralModel device_id must be a nonnegative integer in range.");
    }
    options.device_id = found->get<int>();
  }
  if (const auto found = settings.find("allow_cpu_fallback");
      found != settings.end()) {
    if (!found->is_boolean()) {
      throw std::invalid_argument(
          "NeuralModel allow_cpu_fallback must be boolean.");
    }
    options.allow_cpu_fallback = found->get<bool>();
  }
  return options;
}

std::vector<std::uint8_t>
readNeuralModelBytes(const std::filesystem::path &source,
                     const std::atomic_bool *cancelled) {
  std::ifstream input(source, std::ios::binary | std::ios::ate);
  const std::streamsize size = input.tellg();
  if (!input || size <= 0 ||
      static_cast<std::uintmax_t>(size) > runtime::neural::MaximumTensorBytes) {
    throw std::invalid_argument(
        "NeuralModel source must be readable, nonempty and at most 64 MiB.");
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  input.seekg(0);
  std::size_t offset = 0;
  while (offset < bytes.size()) {
    if (cancelled && cancelled->load()) {
      throw std::runtime_error("Neural model load cancelled.");
    }
    const auto count =
        std::min<std::size_t>(64U * 1024U, bytes.size() - offset);
    input.read(reinterpret_cast<char *>(bytes.data() + offset), count);
    if (input.gcount() != static_cast<std::streamsize>(count)) {
      throw std::runtime_error(
          "NeuralModel source changed or could not be read completely.");
    }
    offset += count;
  }
  if (input.peek() != std::char_traits<char>::eof()) {
    throw std::runtime_error("NeuralModel source changed while reading.");
  }
  return bytes;
}

Json inspectNeuralModelAsset(const std::filesystem::path &source,
                             const Json &settings) {
  const auto requested = parseNeuralModelSettings(settings);
  const auto bytes = readNeuralModelBytes(source);
  const auto model = runtime::neural::Model::load(
      bytes, {.provider = "cpu", .allow_cpu_fallback = false});
  return {{"format", "onnx"},
          {"embedded_weights", true},
          {"source_bytes", bytes.size()},
          {"inspection_provider", "cpu"},
          {"inputs", specifications(model->signature().inputs)},
          {"outputs", specifications(model->signature().outputs)},
          {"settings",
           {{"provider", requested.provider},
            {"device_id", requested.device_id},
            {"allow_cpu_fallback", requested.allow_cpu_fallback}}}};
}

Json neuralModelSettingsSchema() {
  return {{"type", "object"},
          {"additionalProperties", false},
          {"properties",
           {{"provider",
             {{"type", "string"},
              {"enum", {"auto", "cpu", "cuda", "migraphx", "openvino"}}}},
            {"device_id",
             {{"type", "integer"},
              {"minimum", 0},
              {"maximum", std::numeric_limits<int>::max()}}},
            {"allow_cpu_fallback", {{"type", "boolean"}}}}}};
}
} // namespace demi::assets
