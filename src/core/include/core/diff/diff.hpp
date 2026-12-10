#pragma once
#include <cstdint>
#include <optional>
#include <span>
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
  bool binary{};
  std::vector<Hunk> hunks{};
  bool operator==(const FileDiff&) const = default;
};
std::optional<std::vector<FileDiff>> parse_diff(std::string_view text);
namespace diff_detail {
bool consume(std::string_view& text, std::string_view prefix);
std::optional<std::uint32_t> to_number(std::string_view digits);
bool read_mode(std::string& into, std::string_view mode);
bool read_path(std::string& into, std::string_view text, std::string_view prefix);
bool read_extended(FileDiff& file, std::string_view line);
bool read_binary(std::span<const std::string> lines);
void join_type_change(FileDiff& deleted, const FileDiff& added);
}
}
