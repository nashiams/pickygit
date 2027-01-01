#include <termios.h>
#include <unistd.h>

#include "terminal/waiting.hpp"
namespace pickygit {
void tui_detail::drop_waiting_keys() { static_cast<void>(tcflush(STDIN_FILENO, TCIFLUSH)); }
}
