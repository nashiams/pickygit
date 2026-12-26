#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <ranges>
#include <sstream>
#include <string>
#include <system_error>

#include "app/hints.hpp"
#include "config.hpp"
namespace pickygit {
HintCounts read_hint_counts() {
  HintCounts counts{};
  const std::optional<std::filesystem::path> folder = app_detail::config_folder();
  if (!folder) {
    return counts;
  }
  std::ifstream in(*folder / "hints", std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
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
    std::error_code error{};
    static_cast<void>(std::filesystem::create_directories(*folder, error));
    std::ofstream out(*folder / "hints", std::ios::binary);
    for (const auto& [action, count] : counts) {
      out << action << ' ' << count << '\n';
    }
  }
}
}
