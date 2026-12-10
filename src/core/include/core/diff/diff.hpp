#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace pickygit {
struct Hunk {
  std::uint32_t old_start{};
  std::uint32_t old_count{};
  std::uint32_t new_start{};
  std::uint32_t new_count{};
  std::vector<std::string> lines{};
  bool operator==(const Hunk&) const = default;
};
struct FileDiff {
  std::string old_path{};
  std::string new_path{};
  std::string old_mode{};
  std::string new_mode{};
  std::string old_id{};
  std::string new_id{};
  std::vector<Hunk> hunks{};
  bool operator==(const FileDiff&) const = default;
};
std::optional<std::vector<FileDiff>> parse_diff(std::string_view text);
}
