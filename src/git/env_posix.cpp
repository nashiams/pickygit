#include <termios.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
std::string variable(std::string_view name) {
  using Kept = std::unique_ptr<char, decltype([](auto) {})>;
  const Kept value(std::getenv(std::string(name).c_str()));
  return value ? std::string(value.get()) : std::string();
}

std::vector<std::filesystem::path> git_candidates() {
  const std::string path = variable("PATH");
  std::vector<std::filesystem::path> found{};
  for (const auto folder : std::views::split(path, ':')) {
    found.push_back(std::filesystem::path(folder.begin(), folder.end()) / "git");
  }
  return found;
}

std::function<void()> lend_terminal() {
  termios modes{};
  static_cast<void>(tcgetattr(STDIN_FILENO, &modes));
  static_cast<void>(std::signal(SIGINT, SIG_IGN));
  static_cast<void>(std::signal(SIGQUIT, SIG_IGN));
  return [modes] {
    static_cast<void>(std::signal(SIGINT, SIG_DFL));
    static_cast<void>(std::signal(SIGQUIT, SIG_DFL));
    static_cast<void>(tcsetattr(STDIN_FILENO, TCSANOW, &modes));
  };
}

Result<std::filesystem::path> on_disk(std::string_view text) { return std::filesystem::path(text); }
}
