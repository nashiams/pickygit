#include <windows.h>

#include "terminal.hpp"
namespace pickygit {
bool in_a_terminal() {
  DWORD mode{};
  return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode) != 0 &&
         GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
}
}
