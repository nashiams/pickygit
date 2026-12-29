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
#include <system_error>

#include "git/env.hpp"
#include "system.hpp"
namespace pickygit::app_detail {
std::optional<std::filesystem::path> config_folder() {
  const std::string given = variable("APPDATA");
  const std::filesystem::path folder(std::u8string(given.begin(), given.end()));
  if (folder.is_absolute()) {
    return folder / "pickygit";
  }
  return std::nullopt;
}

std::expected<int, std::error_code> try_lock(const std::filesystem::path& path) {
  int file{};
  if (_wsopen_s(&file, path.c_str(), _O_CREAT | _O_RDWR | _O_NOINHERIT, _SH_DENYRW,
                _S_IREAD | _S_IWRITE) == 0) {
    return file;
  }
  const unsigned long why = _doserrno;
  return std::unexpected(std::error_code(why == ERROR_SHARING_VIOLATION ? 0 : static_cast<int>(why),
                                         std::system_category()));
}

void unlock(int file) { static_cast<void>(_close(file)); }
}
