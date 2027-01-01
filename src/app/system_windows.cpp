#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#include <windows.h>

#include <cstdlib>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "git/env.hpp"
#include "system.hpp"
namespace pickygit {
namespace {
std::optional<std::filesystem::path> user_folder(std::string_view name) {
  const std::string given = variable(name);
  const std::filesystem::path folder(std::u8string(given.begin(), given.end()));
  if (folder.is_absolute()) {
    return folder / "pickygit";
  }
  return std::nullopt;
}
}

std::optional<std::filesystem::path> app_detail::config_folder() { return user_folder("APPDATA"); }

Result<std::filesystem::path> cache_folder() {
  const std::optional<std::filesystem::path> folder = user_folder("LOCALAPPDATA");
  return folder ? Result<std::filesystem::path>(*folder)
                : std::unexpected(
                      Error{Exit::usage, "no cache folder: set LOCALAPPDATA to a full path"});
}

app_detail::Locked app_detail::try_lock(const std::filesystem::path& path) {
  int file{};
  if (_wsopen_s(&file, path.c_str(), _O_CREAT | _O_RDWR | _O_NOINHERIT, _SH_DENYRW,
                _S_IREAD | _S_IWRITE) == 0) {
    return Lock(nullptr, [file](auto) { static_cast<void>(_close(file)); });
  }
  const unsigned long why = _doserrno;
  return std::unexpected(std::error_code(why == ERROR_SHARING_VIOLATION ? 0 : static_cast<int>(why),
                                         std::system_category()));
}
}
