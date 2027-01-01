#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <expected>
#include <filesystem>
#include <optional>
#include <string_view>
#include <system_error>

#include "git/env.hpp"
#include "system.hpp"
namespace pickygit {
namespace {
std::optional<std::filesystem::path> user_folder(std::string_view name, std::string_view usual) {
  const std::filesystem::path given = variable(name);
  if (given.is_absolute()) {
    return given / "pickygit";
  }
  const std::filesystem::path home = variable("HOME");
  if (home.is_absolute()) {
    return home / usual / "pickygit";
  }
  return std::nullopt;
}
}

std::optional<std::filesystem::path> app_detail::config_folder() {
  return user_folder("XDG_CONFIG_HOME", ".config");
}

Result<std::filesystem::path> cache_folder() {
  const std::optional<std::filesystem::path> folder = user_folder("XDG_CACHE_HOME", ".cache");
  return folder ? Result<std::filesystem::path>(*folder)
                : std::unexpected(Error{
                      Exit::usage, "no cache folder: set XDG_CACHE_HOME or HOME to a full path"});
}

app_detail::Locked app_detail::try_lock(const std::filesystem::path& path) {
  const int file = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, DEFFILEMODE);
  Lock lock(nullptr, [file](auto) { static_cast<void>(close(file)); });
  if (file != -1 && flock(file, LOCK_EX | LOCK_NB) == 0) {
    return lock;
  }
  const int why = errno;
  return std::unexpected(std::error_code(why == EWOULDBLOCK ? 0 : why, std::system_category()));
}
}
