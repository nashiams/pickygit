#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "core/base.hpp"

void give_keys_to_console() {
  const bool raw = _setmode(_fileno(stdin), _O_BINARY) != -1;
  PICKYGIT_ASSERT(raw);
  std::string bytes{};
  for (int letter = std::fgetc(stdin); letter != EOF; letter = std::fgetc(stdin)) {
    bytes += static_cast<char>(letter);
  }
  static_cast<void>(FreeConsole());
  const bool made =
      AllocConsole() != 0 &&
      SetStdHandle(STD_INPUT_HANDLE, CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE,
                                                 FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                                 OPEN_EXISTING, 0, nullptr)) != 0;
  PICKYGIT_ASSERT(made);
  std::vector<INPUT_RECORD> records(bytes.size());
  for (std::size_t at = 0; at < bytes.size(); ++at) {
    records[at].EventType = KEY_EVENT;
    records[at].Event.KeyEvent.bKeyDown = TRUE;
    records[at].Event.KeyEvent.wRepeatCount = 1;
    records[at].Event.KeyEvent.uChar.UnicodeChar =
        static_cast<wchar_t>(static_cast<unsigned char>(bytes[at]));
  }
  DWORD written = 0;
  const bool sent = WriteConsoleInputW(GetStdHandle(STD_INPUT_HANDLE), records.data(),
                                       static_cast<DWORD>(records.size()), &written) != 0 &&
                    written == records.size();
  PICKYGIT_ASSERT(sent);
}
