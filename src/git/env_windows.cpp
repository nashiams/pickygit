#include <windows.h>

#include <csignal>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/utf8.hpp"
#include "git/env.hpp"
#include "git/repo.hpp"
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

std::function<void()> lend_terminal() {
  DWORD in{};
  DWORD out{};
  static_cast<void>(GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &in));
  static_cast<void>(GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &out));
  static_cast<void>(std::signal(SIGINT, SIG_IGN));
  return [in, out] {
    static_cast<void>(std::signal(SIGINT, SIG_DFL));
    static_cast<void>(SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), in));
    static_cast<void>(SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), out));
  };
}

Result<std::filesystem::path> on_disk(std::string_view text) {
  const std::string shown = escape_non_utf8(text);
  if (shown != text) {
    return refuse("path is not UTF-8: " + shown);
  }
  const std::wstring path = native(text).make_preferred().native();
  return path.starts_with(LR"(\\)") ? LR"(\\?\UNC)" + path.substr(1) : LR"(\\?\)" + path;
}
}
