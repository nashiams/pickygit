#include <crt_externs.h>

#include "entry.hpp"
#include "git/env.hpp"
namespace pickygit {
Environment own_environment() { return environment_of(*_NSGetEnviron()); }
}
