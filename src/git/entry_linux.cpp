#include <unistd.h>

#include "entry.hpp"
#include "git/env.hpp"
namespace pickygit {
Environment own_environment() { return environment_of(environ); }
}
