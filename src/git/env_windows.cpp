#include <windows.h>

#include <cstddef>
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
  std::string utf8{};
  utf8.resize(static_cast<std::size_t>(
      WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(),
                          static_cast<int>(utf8.size()), nullptr, nullptr)));
  utf8.resize(static_cast<std::size_t>(
      WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(),
                          static_cast<int>(utf8.size()), nullptr, nullptr)));
  return utf8;
}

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
