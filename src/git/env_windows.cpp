#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "git/env.hpp"
namespace pickygit {
namespace {
std::string utf8(std::wstring_view text) {
  const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                       nullptr, 0, nullptr, nullptr);
  std::string converted(static_cast<std::size_t>(size), '\0');
  return WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                             converted.data(), size, nullptr, nullptr) == size
             ? converted
             : std::string();
}
}

Environment own_environment() {
  const std::unique_ptr<wchar_t, decltype([](auto block) {
                          static_cast<void>(FreeEnvironmentStringsW(block));
                        })>
      block(GetEnvironmentStringsW());
  Environment variables{};
  std::size_t at = 0;
  for ([[maybe_unused]] const std::size_t round :
       std::views::iota(std::size_t{}, block ? std::size_t{UINT16_MAX} : std::size_t{})) {
    const std::wstring_view entry(block.get() + at);
    if (entry.empty()) {
      return variables;
    }
    at += entry.size() + 1;
    const std::string text = utf8(entry);
    const std::size_t equals = text.find('=');
    if (equals != std::string::npos) {
      variables.emplace_back(text.substr(0, equals), text.substr(equals + 1));
    }
  }
  return variables;
}

bool same_name(std::string_view one, std::string_view other) {
  const std::wstring left(one.begin(), one.end());
  const std::wstring right(other.begin(), other.end());
  return CompareStringOrdinal(left.data(), static_cast<int>(left.size()), right.data(),
                              static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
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
