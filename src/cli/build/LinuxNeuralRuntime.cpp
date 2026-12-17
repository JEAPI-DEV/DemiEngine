#include "cli/build/LinuxNeuralRuntime.h"

#include "DemiNeuralRuntimeConfig.h"
#include "demi/assets/AssetHash.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace demi::build {
namespace {
namespace fs = std::filesystem;

bool allowedLibrary(const std::string &name) {
  if (name.starts_with("libonnxruntime_providers_") &&
      name != "libonnxruntime_providers_shared.so" &&
      name != "libonnxruntime_providers_cuda.so" &&
      name != "libonnxruntime_providers_migraphx.so" &&
      name != "libonnxruntime_providers_openvino.so") {
    return false;
  }
  static constexpr std::array prefixes{
      "libonnxruntime", "libcudart", "libcublas", "libcudnn",
      "libcufft",       "libcurand", "libnvrtc",  "libnvJitLink"};
  return std::ranges::any_of(prefixes, [&name](const char *prefix) {
    if (!name.starts_with(prefix)) {
      return false;
    }
    const auto suffix = name.find(".so");
    return suffix != std::string::npos &&
           (suffix + 3 == name.size() || name[suffix + 3] == '.');
  });
}

fs::path containedFile(const fs::path &root, const fs::path &source) {
  const auto resolved = fs::canonical(source);
  const auto relative = resolved.lexically_relative(root);
  if (relative.empty() || *relative.begin() == ".." ||
      !fs::is_regular_file(resolved)) {
    throw std::runtime_error("Neural runtime file escapes its distribution: " +
                             source.string());
  }
  return resolved;
}

void copyFile(const fs::path &source, const fs::path &target) {
  fs::create_directories(target.parent_path());
  fs::copy_file(source, target, fs::copy_options::overwrite_existing);
}
} // namespace

std::vector<fs::path> configuredNeuralRuntimeRoots() {
  std::vector<fs::path> roots{NeuralRuntimeRoot};
  std::istringstream input(NeuralGpuRuntimeRoots);
  std::string directory;
  while (std::getline(input, directory, ';')) {
    if (!directory.empty()) {
      roots.emplace_back(directory);
    }
  }
  return roots;
}

nlohmann::json stageNeuralRuntime(const std::vector<fs::path> &roots,
                                  const fs::path &stagingDirectory,
                                  const fs::path &noticesDirectory,
                                  bool includeGpu) {
  nlohmann::json report = nlohmann::json::array();
  std::map<std::string, std::string> copiedLibraries;
  for (std::size_t index = 0; index < roots.size(); ++index) {
    if (!includeGpu && index > 0) {
      break;
    }
    const auto root = fs::canonical(roots[index]);
    const auto license = containedFile(root, root / "LICENSE");
    const auto notices = noticesDirectory / ("neural-" + std::to_string(index));
    copyFile(license, notices / "LICENSE");
    if (fs::exists(root / "ThirdPartyNotices.txt")) {
      copyFile(containedFile(root, root / "ThirdPartyNotices.txt"),
               notices / "ThirdPartyNotices.txt");
    }
    std::vector<fs::path> libraries;
    for (const auto &entry : fs::directory_iterator(root / "lib")) {
      if (!includeGpu &&
          !entry.path().filename().string().starts_with("libonnxruntime.so")) {
        continue;
      }
      if (allowedLibrary(entry.path().filename().string())) {
        libraries.push_back(entry.path());
      }
    }
    std::ranges::sort(libraries);
    if (libraries.empty()) {
      throw std::runtime_error("No supported neural runtime libraries in " +
                               root.string());
    }
    for (const auto &library : libraries) {
      const auto source = containedFile(root, library);
      std::array<char, 4> magic{};
      std::ifstream input(source, std::ios::binary);
      input.read(magic.data(), magic.size());
      if (magic != std::array<char, 4>{'\x7f', 'E', 'L', 'F'}) {
        throw std::runtime_error("Neural runtime library is not ELF: " +
                                 source.string());
      }
      const auto hash = assets::hashFile(source);
      if (!hash) {
        throw std::runtime_error("Could not hash neural runtime library");
      }
      const auto name = library.filename().string();
      const auto [existing, inserted] = copiedLibraries.emplace(name, *hash);
      if (!inserted) {
        if (existing->second != *hash) {
          throw std::runtime_error("Conflicting neural runtime library: " +
                                   name);
        }
        continue;
      }
      // Materialize SONAME aliases so no packaged symlink can escape the
      // bundle.
      const auto relative = fs::path("lib") / name;
      copyFile(source, stagingDirectory / relative);
      report.push_back({{"path", relative.generic_string()}, {"hash", *hash}});
    }
  }
  if (!copiedLibraries.contains("libonnxruntime.so.1")) {
    throw std::runtime_error(
        "Neural runtime distribution lacks libonnxruntime.so.1");
  }
  return report;
}
} // namespace demi::build
