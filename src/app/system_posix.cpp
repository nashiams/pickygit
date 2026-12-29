#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <expected>
#include <filesystem>
#include <optional>
#include <system_error>

#include "git/env.hpp"
#include "system.hpp"
namespace pickygit::app_detail {
std::optional<std::filesystem::path> config_folder() {
  const std::filesystem::path given = variable("XDG_CONFIG_HOME");
  if (given.is_absolute()) {
    return given / "pickygit";
  }
  const std::filesystem::path home = variable("HOME");
  if (home.is_absolute()) {
    return home / ".config" / "pickygit";
  }
  return std::nullopt;
}

std::expected<int, std::error_code> try_lock(const std::filesystem::path& path) {
  const int file = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, DEFFILEMODE);
  if (file != -1 && flock(file, LOCK_EX | LOCK_NB) == 0) {
    return file;
  }
  const int why = errno;
  unlock(file);
  return std::unexpected(std::error_code(why == EWOULDBLOCK ? 0 : why, std::system_category()));
}

void unlock(int file) { static_cast<void>(close(file)); }
}
