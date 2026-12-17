#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>
#include <vector>

namespace demi::build {

// Explicit redistributable roots only; never searches system driver locations.
// Each root contains lib/ and LICENSE (optional ThirdPartyNotices.txt).
[[nodiscard]] nlohmann::json
stageNeuralRuntime(const std::vector<std::filesystem::path> &roots,
                   const std::filesystem::path &stagingDirectory,
                   const std::filesystem::path &noticesDirectory,
                   bool includeGpu = true);

[[nodiscard]] std::vector<std::filesystem::path> configuredNeuralRuntimeRoots();

} // namespace demi::build
