#include "demi/assets/AssetImporter.h"
#include "demi/assets/AssetRegistry.h"
#include "demi/assets/NeuralModelAsset.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace {
using Json = nlohmann::json;
using namespace demi;
using namespace demi::assets;

void expect(bool condition, const std::string &message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

template <typename Function> void rejects(Function function) {
  bool rejected = false;
  try {
    function();
  } catch (const std::exception &) {
    rejected = true;
  }
  expect(rejected, "Invalid NeuralModel contract was accepted");
}

std::filesystem::path fixture(std::string_view name) {
  return std::filesystem::path(__FILE__).parent_path() / "fixtures/neural" /
         name;
}

std::string read(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  expect(bool(input), "Cannot read test source: " + path.string());
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}

void write(const std::filesystem::path &path, const std::string &bytes) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream output(path, std::ios::binary);
  output << bytes;
  expect(bool(output), "Cannot write test source: " + path.string());
}

struct TemporaryProject {
  TemporaryProject() {
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    path = std::filesystem::temp_directory_path() /
           ("demi-neural-assets-" + std::to_string(stamp));
    write(path / "demi.project.json",
          R"({"format_version":1,"name":"Neural asset test","scenes":[]})");
  }
  ~TemporaryProject() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
  std::filesystem::path path;
};

void settingsAndInspection() {
  const auto defaults = parseNeuralModelSettings(Json::object());
  expect(defaults.provider == "auto",
         "Default model provider is not GPU-first");
  for (const auto &provider : {"auto", "cpu", "cuda", "migraphx", "openvino"}) {
    const auto options = parseNeuralModelSettings({{"provider", provider}});
    expect(options.provider == provider, "Canonical provider changed");
  }
  const auto configured = parseNeuralModelSettings(
      {{"provider", "cuda"}, {"device_id", 2}, {"allow_cpu_fallback", false}});
  expect(configured.device_id == 2 && !configured.allow_cpu_fallback,
         "Explicit device/fallback policy was ignored");
  const Json invalid[] = {
      Json::array(),
      {{"provider", 1}},
      {{"provider", "CUDA"}},
      {{"provider", "CUDAExecutionProvider"}},
      {{"provider", "unknown"}},
      {{"provider", "rocm"}},
      {{"device_id", -1}},
      {{"device_id", 0.5}},
      {{"device_id", true}},
      {{"device_id", std::uint64_t(std::numeric_limits<int>::max()) + 1}},
      {{"allow_cpu_fallback", 1}},
      {{"unexpected_setting", true}}};
  for (const auto &settings : invalid) {
    rejects([&] { (void)parseNeuralModelSettings(settings); });
  }
  // Import inspection must not require the requested deployment GPU to exist.
  const auto inspected = inspectNeuralModelAsset(
      fixture("recurrent.onnx"), {{"provider", "cuda"},
                                  {"device_id", 123},
                                  {"allow_cpu_fallback", false}});
  expect(inspected.at("inspection_provider") == "cpu" &&
             inspected.at("settings").at("provider") == "cuda" &&
             inspected.at("embedded_weights") == true,
         "CPU authoring inspection changed deployment settings");
  const auto &input = inspected.at("inputs").at(0);
  expect(input.at("name") == "observation" && input.at("dtype") == "float32" &&
             input.at("shape") == Json::array({-1, 2}) &&
             input.at("symbols").at(0) == "batch" &&
             inspected.at("outputs").at(0).at("name") == "action",
         "Inspection lost generic named tensor signature");
  rejects([] {
    (void)inspectNeuralModelAsset(fixture("external.onnx"), Json::object());
  });
  rejects([] {
    (void)inspectNeuralModelAsset(fixture("unsupported_string.onnx"),
                                  Json::object());
  });
}

void importAndTransactionalReimport() {
  TemporaryProject project;
  const auto source = project.path / "incoming/policy.onnx";
  write(source, read(fixture("recurrent.onnx")));
  const auto imported = importAsset({.projectDirectory = project.path,
                                     .source = source,
                                     .id = "asset://neural/policy"});
  expect(!hasErrors(imported.diagnostics), "Valid ONNX import failed");
  const auto manifest = loadAssetManifest(imported.manifestPath);
  expect(manifest && manifest->type == "NeuralModel" &&
             manifest->importer == "onnx" && !manifest->generatedOutputPath,
         "ONNX import lost type or created an unnecessary generated mirror");
  const auto originalManifest = read(imported.manifestPath);
  for (const auto &broken :
       {std::string("malformed ONNX"), read(fixture("external.onnx"))}) {
    write(manifest->sourcePath, broken);
    expect(hasErrors(reimportAsset(imported.manifestPath)),
           "Malformed/external ONNX reimport succeeded");
    expect(read(imported.manifestPath) == originalManifest,
           "Failed ONNX reimport published changed manifest metadata");
  }
  write(manifest->sourcePath, read(fixture("typed_identity.onnx")));
  expect(!hasErrors(reimportAsset(imported.manifestPath)),
         "Valid ONNX reimport failed");
  const auto changed = loadAssetManifest(imported.manifestPath);
  expect(changed && changed->sourceHash != manifest->sourceHash,
         "Successful ONNX reimport retained the old source hash");

  for (const auto &name : {"malformed", "external"}) {
    const auto invalidSource =
        project.path / "incoming" / (std::string(name) + ".onnx");
    write(invalidSource, std::string(name) == "external"
                             ? read(fixture("external.onnx"))
                             : "malformed ONNX");
    const auto rejected =
        importAsset({.projectDirectory = project.path,
                     .source = invalidSource,
                     .id = "asset://neural/" + std::string(name)});
    expect(hasErrors(rejected.diagnostics) &&
               !std::filesystem::exists(rejected.manifestPath),
           "Invalid ONNX import published a manifest");
  }
}
} // namespace

int main() {
  try {
    settingsAndInspection();
    importAndTransactionalReimport();
    std::cout << "Neural asset settings, signatures and transactional import "
                 "passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
