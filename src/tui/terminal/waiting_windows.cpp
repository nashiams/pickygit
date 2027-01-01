#include <windows.h>

#include "terminal/waiting.hpp"
namespace pickygit {
void tui_detail::drop_waiting_keys() {
  static_cast<void>(FlushConsoleInputBuffer(GetStdHandle(STD_INPUT_HANDLE)));
}
}
