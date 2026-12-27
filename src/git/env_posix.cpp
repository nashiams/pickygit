#include <stdlib.h>

#include <cstdlib>
#include <filesystem>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
std::string variable(std::string_view name) {
  const std::string key(name);
  return std::getenv(key.c_str()) == nullptr ? std::string()
                                             : std::string(std::getenv(key.c_str()));
}

bool set_variable(std::string_view name, const std::string& value) {
  return setenv(std::string(name).c_str(), value.c_str(), 1) == 0;
}

bool remove_variable(std::string_view name) { return unsetenv(std::string(name).c_str()) == 0; }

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
