#include <stdlib.h>

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

#include "fixture.hpp"
namespace pickygit {
std::optional<std::string> environment(const std::string& name) {
  using Kept = std::unique_ptr<char, decltype([](auto) {})>;
  const Kept value(std::getenv(name.c_str()));
  return value ? std::optional<std::string>(value.get()) : std::nullopt;
}

bool set_environment(const std::string& name, const std::string& value) {
  return setenv(name.c_str(), value.c_str(), 1) == 0;
}

bool remove_environment(const std::string& name) { return unsetenv(name.c_str()) == 0; }
}
