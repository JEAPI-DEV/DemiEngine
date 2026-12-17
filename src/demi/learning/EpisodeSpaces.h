#pragma once

#include <nlohmann/json.hpp>
#include <string_view>

namespace demi::learning {

// Checks the same declared spaces used by the Python Gymnasium adapter.
void validateEpisodeValue(const nlohmann::json &space,
                          const nlohmann::json &value,
                          std::string_view ignoredImageKey = {});

} // namespace demi::learning
