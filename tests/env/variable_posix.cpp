#include <stdlib.h>

#include <cstdlib>
#include <string>

#include "fixture.hpp"
namespace pickygit {
std::string environment(const std::string& name) {
  return std::getenv(name.c_str()) == nullptr ? std::string()
                                              : std::string(std::getenv(name.c_str()));
}

bool set_environment(const std::string& name, const std::string& value) {
  return setenv(name.c_str(), value.c_str(), 1) == 0;
}

bool remove_environment(const std::string& name) { return unsetenv(name.c_str()) == 0; }
}
