#include <windows.h>

#include <cstddef>
#include <string>
#include <string_view>

#include "fixture.hpp"
namespace pickygit {
namespace {
std::wstring wide(std::string_view text) {
  const int size =
      MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring converted(static_cast<std::size_t>(size), L'\0');
  return MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                             converted.data(), size) == size
             ? converted
             : std::wstring();
}
}

bool set_variable(std::string_view name, const std::string& value) {
  return SetEnvironmentVariableW(wide(name).c_str(), wide(value).c_str()) != 0;
}

bool remove_variable(std::string_view name) {
  return SetEnvironmentVariableW(wide(name).c_str(), nullptr) != 0;
}
}
