#include <windows.h>

#include <filesystem>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
bool set_variable(std::string_view name, const std::string& value) {
  const std::filesystem::path text(std::u8string(value.begin(), value.end()));
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(), text.c_str()) != 0;
}

bool remove_variable(std::string_view name) {
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(), nullptr) != 0;
}

std::vector<std::filesystem::path> git_candidates() {
  const DWORD size = GetEnvironmentVariableW(L"PATH", nullptr, 0);
  std::wstring path(size, L'\0');
  path.resize(GetEnvironmentVariableW(L"PATH", path.data(), size));
  std::vector<std::filesystem::path> found{};
  for (const auto folder : std::views::split(path, L';')) {
    found.push_back(std::filesystem::path(folder.begin(), folder.end()) / "git.exe");
  }
  return found;
}
}
