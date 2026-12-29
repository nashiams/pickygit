#include <cstdlib>
#include <filesystem>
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
}
