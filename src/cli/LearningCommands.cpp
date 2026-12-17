#include "cli/LearningCommands.h"
#include "cli/CommandLine.h"
#include "cli/project/ProjectDiscovery.h"

#include <cerrno>
#include <cstring>
#include <utility>
#if defined(__linux__)
#include <unistd.h>
#endif

namespace demi::cli {
int runLearningCommand(const std::vector<std::string> &arguments,
                       const std::filesystem::path &sourceRoot,
                       const std::filesystem::path &executable,
                       std::ostream &output, std::ostream &error) {
  CLI::App parser{"Design and train project-owned neural models", "demi learn"};
  std::string mode;
  std::string requestedProject;
  std::string task = "script://scripts/learning.lua";
  std::string directory;
  std::string device;
  std::string initializeFrom;
#ifdef DEMI_LEARNING_PYTHON
  std::string python = DEMI_LEARNING_PYTHON;
#else
  std::string python;
#endif
  int steps = 0;
  int episodes = 0;
  int seed = 0;
  bool resume = false;
  bool install = false;
  parser.add_option("operation", mode)
      ->required()
      ->check(CLI::IsMember({"inspect", "train", "evaluate", "export"}));
  parser.add_option("--project", requestedProject);
  parser.add_option("--task", task);
  parser.add_option("--output", directory);
  parser.add_option(
      "--initialize-from", initializeFrom,
      "Initialize compatible policy weights; start a new optimizer/run");
  parser.add_option("--python", python,
                    "Override the configured training interpreter");
  parser.add_option("--device", device)
      ->check(CLI::IsMember({"auto", "cuda", "cpu"}));
  const auto stepOption =
      parser.add_option("--steps", steps)->check(CLI::PositiveNumber);
  const auto episodeOption =
      parser.add_option("--episodes", episodes)->check(CLI::PositiveNumber);
  const auto seedOption =
      parser.add_option("--seed", seed)->check(CLI::NonNegativeNumber);
  parser.add_flag("--resume", resume);
  parser.add_flag("--install", install);
  if (const auto status = parseCommand(parser, arguments, 1, output, error)) {
    return *status;
  }
  const auto project = resolveProjectFile(requestedProject);
  if (project.empty()) {
    error << "No project found. Use --project <project>.\n";
    return 2;
  }
  if (python.empty()) {
    error << "Training needs the optional developer backend. Configure with "
             "DEMI_BUILD_LEARNING=ON and Python3_EXECUTABLE, or pass --python "
             "for an environment with the native learning module.\n";
    return 2;
  }
  const auto worker = sourceRoot / "tools/learning/train.py";
  if (!std::filesystem::is_regular_file(worker)) {
    error << "Training tools are not installed in this engine distribution. "
             "Use a development build with tools/learning.\n";
    return 2;
  }
  std::vector<std::string> command{
      python,
      "-u",
      worker.string(),
      mode,
      "--project",
      std::filesystem::absolute(project).string(),
      "--task",
      task,
      "--native-module-dir",
      std::filesystem::canonical(executable).parent_path().string(),
      "--demi-executable",
      executable.string()};
  for (const auto &[option, value] : {std::pair{"--output", directory},
                                      {"--device", device},
                                      {"--initialize-from", initializeFrom}}) {
    if (!value.empty()) {
      command.insert(command.end(), {option, value});
    }
  }
  if (*stepOption) {
    command.insert(command.end(), {"--steps", std::to_string(steps)});
  }
  if (*episodeOption) {
    command.insert(command.end(), {"--episodes", std::to_string(episodes)});
  }
  if (*seedOption) {
    command.insert(command.end(), {"--seed", std::to_string(seed)});
  }
  if (resume) {
    command.push_back("--resume");
  }
  if (install) {
    command.push_back("--install");
  }
#if defined(__linux__)
  // Replace this CLI process: stdout, exit status and Ctrl-C belong directly
  // to the training worker. Arguments are never interpreted by a shell.
  std::vector<char *> argv;
  for (auto &argument : command) {
    argv.push_back(argument.data());
  }
  argv.push_back(nullptr);
  output.flush();
  error.flush();
  execvp(argv.front(), argv.data());
  error << "Could not start training backend: " << std::strerror(errno) << '\n';
  return 1;
#else
  error
      << "The training launcher currently requires a Linux development host.\n";
  return 2;
#endif
}
} // namespace demi::cli
