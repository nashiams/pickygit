#include <cstdlib>
#include <filesystem>
#include <ranges>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
bool same_name(std::string_view one, std::string_view other) { return one == other; }

std::vector<std::filesystem::path> git_candidates() {
  const std::string_view path =
      std::getenv("PATH") == nullptr ? std::string_view() : std::string_view(std::getenv("PATH"));
  std::vector<std::filesystem::path> found{};
  for (const auto folder : std::views::split(path, ':')) {
    found.push_back(std::filesystem::path(folder.begin(), folder.end()) / "git");
  }
  return found;
}
}
