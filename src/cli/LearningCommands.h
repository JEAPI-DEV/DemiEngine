#pragma once

#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

namespace demi::cli {
int runLearningCommand(const std::vector<std::string> &arguments,
                       const std::filesystem::path &sourceRoot,
                       const std::filesystem::path &executable,
                       std::ostream &output, std::ostream &error);
}
