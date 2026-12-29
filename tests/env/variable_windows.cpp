#include <windows.h>

#include <cstddef>
#include <optional>
#include <string>

#include "fixture.hpp"
namespace pickygit {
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
  const int length = static_cast<int>(value.size());
  std::wstring text(
      static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, value.data(), length, nullptr, 0)),
      L'\0');
  text.resize(static_cast<std::size_t>(MultiByteToWideChar(
      CP_UTF8, 0, value.data(), length, text.data(), static_cast<int>(text.size()))));
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(), text.c_str()) != 0;
}

bool remove_environment(const std::string& name) {
  return SetEnvironmentVariableW(std::wstring(name.begin(), name.end()).c_str(), nullptr) != 0;
}
}
