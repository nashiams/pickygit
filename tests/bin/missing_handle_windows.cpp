#include <windows.h>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "core/base.hpp"

namespace {
using Owned =
    std::unique_ptr<void, decltype([](auto handle) { static_cast<void>(CloseHandle(handle)); })>;
}

int wmain(int argc, wchar_t* argv[]) {
  const std::span<wchar_t*> args(argv, static_cast<std::size_t>(argc));
  if (args.size() < 3) {
    return static_cast<int>(pickygit::Exit::usage);
  }
  const std::wstring_view missing(args[1]);
  std::wstring line;
  for (const std::wstring_view arg : args.subspan(2)) {
    line.append(L"\"").append(arg).append(L"\" ");
  }
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = missing == L"in" ? nullptr : GetStdHandle(STD_INPUT_HANDLE);
  startup.hStdOutput = missing == L"out" ? nullptr : GetStdHandle(STD_OUTPUT_HANDLE);
  startup.hStdError = missing == L"err" ? nullptr : GetStdHandle(STD_ERROR_HANDLE);
  PROCESS_INFORMATION process{};
  if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup,
                     &process) == 0) {
    return static_cast<int>(pickygit::Exit::bug);
  }
  const Owned thread(process.hThread);
  const Owned child(process.hProcess);
  DWORD code = 0;
  const bool done = WaitForSingleObject(child.get(), INFINITE) == WAIT_OBJECT_0 &&
                    GetExitCodeProcess(child.get(), &code) != 0;
  return done ? static_cast<int>(code) : static_cast<int>(pickygit::Exit::bug);
}
