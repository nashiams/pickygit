#include <windows.h>

#include <filesystem>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
namespace {
std::wstring wide(std::string_view name) { return {name.begin(), name.end()}; }
}

bool set_variable(std::string_view name, const std::string& value) {
  const std::filesystem::path text(std::u8string(value.begin(), value.end()));
  return SetEnvironmentVariableW(wide(name).c_str(), text.c_str()) != 0;
}

bool remove_variable(std::string_view name) {
  return SetEnvironmentVariableW(wide(name).c_str(), nullptr) != 0;
}

std::vector<std::filesystem::path> path_folders() {
  const DWORD size = GetEnvironmentVariableW(L"PATH", nullptr, 0);
  std::wstring path(size, L'\0');
  path.resize(GetEnvironmentVariableW(L"PATH", path.data(), size));
  std::vector<std::filesystem::path> folders;
  for (const auto folder : std::views::split(path, L';')) {
    folders.emplace_back(std::wstring_view(folder.begin(), folder.end()));
  }
  return folders;
}

std::string_view git_file() { return "git.exe"; }
}
