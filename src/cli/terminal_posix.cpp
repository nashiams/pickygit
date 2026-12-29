#include <unistd.h>

#include "terminal.hpp"
namespace pickygit {
bool in_a_terminal() { return isatty(STDIN_FILENO) == 1 && isatty(STDOUT_FILENO) == 1; }
}
