#include <stdlib.h>

#include <cstdlib>
#include <filesystem>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
bool set_variable(std::string_view name, const std::string& value) {
  return setenv(std::string(name).c_str(), value.c_str(), 1) == 0;
}

bool remove_variable(std::string_view name) { return unsetenv(std::string(name).c_str()) == 0; }

std::vector<std::filesystem::path> path_folders() {
  const std::string_view path =
      std::getenv("PATH") == nullptr ? std::string_view() : std::string_view(std::getenv("PATH"));
  std::vector<std::filesystem::path> folders;
  for (const auto folder : std::views::split(path, ':')) {
    folders.emplace_back(std::string_view(folder.begin(), folder.end()));
  }
  return folders;
}

std::string_view git_file() { return "git"; }
}
