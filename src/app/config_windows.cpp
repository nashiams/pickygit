#include <filesystem>
#include <optional>
#include <string>

#include "config.hpp"
#include "git/env.hpp"
namespace pickygit::app_detail {
std::optional<std::filesystem::path> config_folder() {
  const std::string given = variable("APPDATA");
  const std::filesystem::path folder(std::u8string(given.begin(), given.end()));
  if (folder.is_absolute()) {
    return folder / "pickygit";
  }
  return std::nullopt;
}
}
