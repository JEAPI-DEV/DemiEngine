#include "cli/build/LinuxNeuralRuntime.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {
void write(const fs::path &path, const std::string &value) {
  fs::create_directories(path.parent_path());
  std::ofstream output(path, std::ios::binary);
  output << value;
}

template <typename Function> void expectFailure(Function function) {
  bool failed = false;
  try {
    function();
  } catch (const std::exception &) {
    failed = true;
  }
  assert(failed);
}
} // namespace

int main() {
  const auto root = fs::temp_directory_path() / "demi-neural-package-tests";
  fs::remove_all(root);
  const auto sdk = root / "sdk";
  const auto output = root / "bundle";
  write(sdk / "LICENSE", "test license");
  write(sdk / "lib/libonnxruntime.so.1.0", "\x7f"
                                           "ELF-test");
  fs::create_symlink("libonnxruntime.so.1.0", sdk / "lib/libonnxruntime.so.1");
  write(sdk / "lib/libcuda.so.1", "driver must not be copied");
  write(sdk / "lib/libonnxruntime_providers_tensorrt.so", "unused provider");
  const auto stage = [&](const std::vector<fs::path> &roots) {
    return demi::build::stageNeuralRuntime(roots, output, output / "notices");
  };
  const auto report = stage({sdk});
  assert(report.size() == 2);
  assert(fs::is_regular_file(output / "lib/libonnxruntime.so.1"));
  assert(!fs::is_symlink(output / "lib/libonnxruntime.so.1"));
  assert(!fs::exists(output / "lib/libcuda.so.1"));
  assert(!fs::exists(output / "lib/libonnxruntime_providers_tensorrt.so"));
  assert(fs::exists(output / "notices/neural-0/LICENSE"));
  const auto cpuOutput = root / "cpu-bundle";
  const auto cpuReport = demi::build::stageNeuralRuntime(
      {sdk, root / "unused-gpu-sdk"}, cpuOutput, cpuOutput / "notices", false);
  assert(cpuReport.size() == 2);
  assert(!fs::exists(cpuOutput / "lib/libonnxruntime_providers_cuda.so"));

  write(root / "outside.so", "\x7f"
                             "ELF-outside");
  fs::create_symlink(root / "outside.so", sdk / "lib/libcudart.so.12");
  expectFailure([&] { stage({sdk}); });
  fs::remove(sdk / "lib/libcudart.so.12");

  const auto conflicting = root / "conflicting";
  write(conflicting / "LICENSE", "test license");
  write(conflicting / "lib/libonnxruntime.so.1", "\x7f"
                                                 "ELF-conflict");
  expectFailure([&] { stage({sdk, conflicting}); });
  fs::remove(conflicting / "LICENSE");
  expectFailure([&] { stage({conflicting}); });

  write(sdk / "lib/libcudart.so.12", "not an ELF library");
  expectFailure([&] { stage({sdk}); });
  fs::remove_all(root);
}
