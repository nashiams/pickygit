#include <stdlib.h>

#include <string>
#include <string_view>

#include "fixture.hpp"
namespace pickygit {
bool set_variable(std::string_view name, const std::string& value) {
  return setenv(std::string(name).c_str(), value.c_str(), 1) == 0;
}

bool remove_variable(std::string_view name) { return unsetenv(std::string(name).c_str()) == 0; }
}
