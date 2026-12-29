#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <windows.h>

#include <cstddef>
#include <optional>
#include <string>

#include "fixture.hpp"
namespace pickygit {
namespace {
std::wstring wide(const std::string& text) {
  const int length = static_cast<int>(text.size());
  std::wstring out(
      static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), length, nullptr, 0)),
      L'\0');
  out.resize(static_cast<std::size_t>(MultiByteToWideChar(
      CP_UTF8, 0, text.data(), length, out.data(), static_cast<int>(out.size()))));
  return out;
}
}

std::optional<std::string> environment(const std::string& name) {
  const std::wstring wide_name(name.begin(), name.end());
  const DWORD size = GetEnvironmentVariableW(wide_name.c_str(), nullptr, 0);
  if (size == 0) {
    return std::nullopt;
  }
  std::wstring value(size, L'\0');
  value.resize(GetEnvironmentVariableW(wide_name.c_str(), value.data(), size));
  const int length = static_cast<int>(value.size());
  std::string text(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, value.data(), length,
                                                                nullptr, 0, nullptr, nullptr)),
                   '\0');
  text.resize(static_cast<std::size_t>(
      WideCharToMultiByte(CP_UTF8, 0, value.data(), length, text.data(),
                          static_cast<int>(text.size()), nullptr, nullptr)));
  return text;
}

bool set_environment(const std::string& name, const std::string& value) {
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(),
                                 wide(value).c_str()) != 0;
}

bool remove_environment(const std::string& name) {
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(), nullptr) != 0;
}

int hold(const std::string& path) {
  int file{};
  return _wsopen_s(&file, wide(path).c_str(), _O_RDWR | _O_NOINHERIT, _SH_DENYRW, 0) == 0 ? file
                                                                                          : -1;
}

bool let_go(int file) { return _close(file) == 0; }
}
