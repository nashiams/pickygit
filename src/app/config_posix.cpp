#include <filesystem>
#include <optional>

#include "config.hpp"
#include "git/env.hpp"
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
}
