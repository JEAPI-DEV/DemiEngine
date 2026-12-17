#pragma once

#include "demi/runtime/neural/Model.h"

#include <atomic>
#include <filesystem>
#include <nlohmann/json.hpp>

namespace demi::assets {

[[nodiscard]] runtime::neural::ModelOptions
parseNeuralModelSettings(const nlohmann::json &settings);
[[nodiscard]] std::vector<std::uint8_t>
readNeuralModelBytes(const std::filesystem::path &source,
                     const std::atomic_bool *cancelled = nullptr);
// Authoring inspection is explicitly CPU-only, independent of deployment
// provider availability. Memory loading rejects externally stored weights.
[[nodiscard]] nlohmann::json
inspectNeuralModelAsset(const std::filesystem::path &source,
                        const nlohmann::json &settings);
[[nodiscard]] nlohmann::json neuralModelSettingsSchema();

} // namespace demi::assets
