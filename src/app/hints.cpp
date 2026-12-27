#include <cstddef>
#include <filesystem>
#include <optional>
#include <ranges>
#include <sstream>
#include <string>
#include <system_error>

#include "app/hints.hpp"
#include "config.hpp"
#include "files.hpp"
namespace pickygit {
HintCounts read_hint_counts() {
  const std::optional<std::filesystem::path> folder = app_detail::config_folder();
  const std::string text =
      folder ? app_detail::read_text(*folder / "hints").value_or(std::string()) : std::string();
  HintCounts counts{};
  for (const auto line : std::views::split(text, '\n')) {
    std::istringstream row{std::string(line.begin(), line.end())};
    std::string action{};
    std::size_t count{};
    if (row >> action >> count) {
      counts[action] = count;
    }
  }
  return counts;
}

void write_hint_counts(const HintCounts& counts) {
  const std::optional<std::filesystem::path> folder = app_detail::config_folder();
  if (folder) {
    std::string text{};
    for (const auto& [action, count] : counts) {
      text += action + ' ' + std::to_string(count) + '\n';
    }
    std::error_code error{};
    static_cast<void>(std::filesystem::create_directories(*folder, error));
    static_cast<void>(app_detail::replaced(*folder / "hints", text));
  }
}
}
