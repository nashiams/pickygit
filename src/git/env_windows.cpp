#include <windows.h>

#include <filesystem>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
std::string variable(std::string_view name) {
  const std::wstring wide(name.begin(), name.end());
  std::wstring text{};
  text.resize(GetEnvironmentVariableW(wide.c_str(), text.data(), static_cast<DWORD>(text.size())));
  text.resize(GetEnvironmentVariableW(wide.c_str(), text.data(), static_cast<DWORD>(text.size())));
  const std::u8string utf8 = std::filesystem::path(text).u8string();
  return {utf8.begin(), utf8.end()};
}

bool set_variable(std::string_view name, const std::string& value) {
  const std::filesystem::path text(std::u8string(value.begin(), value.end()));
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(), text.c_str()) != 0;
}

bool remove_variable(std::string_view name) {
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(), nullptr) != 0;
}

std::vector<std::filesystem::path> git_candidates() {
  const std::string path = variable("PATH");
  std::vector<std::filesystem::path> found{};
  for (const auto folder : std::views::split(path, ';')) {
    found.push_back(std::filesystem::path(std::u8string(folder.begin(), folder.end())) / "git.exe");
  }
  return found;
}
}
