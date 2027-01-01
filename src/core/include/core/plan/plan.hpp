#pragma once
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/imports/imports.hpp"
namespace pickygit {
struct ChangedFile {
  FileDiff diff{};
  bool code{};
  bool binary{};
  bool link{};
  bool whole{};
  std::vector<Import> imports{};
  std::vector<Import> old_imports{};
  std::uint64_t new_bytes{};
  std::optional<Language> language{};
  std::optional<Language> old_language{};
};
struct Piece {
  std::uint32_t slot{};
  std::vector<std::uint32_t> lines{};
  bool operator==(const Piece&) const = default;
};
struct Comment {
  std::string text{};
  std::optional<Piece> on{};
  bool operator==(const Comment&) const = default;
};
struct Commit {
  std::string title{};
  std::string body{};
  std::string note{};
  std::vector<Comment> comments{};
  bool reviewed{};
  bool operator==(const Commit&) const = default;
};
enum class Held : std::uint8_t { commit, unplaced, left_out };
struct Spot {
  Held held{};
  std::uint32_t commit{};
  auto operator<=>(const Spot&) const = default;
};
struct Plan {
  std::vector<Commit> commits{};
  std::vector<std::vector<Spot>> spots{};
  bool operator==(const Plan&) const = default;
};
Plan plan(std::span<const ChangedFile> files, std::span<const std::string> sample = {});
std::vector<bool> mechanical(std::span<const ChangedFile> files, const Plan& planned);
struct Count {
  std::uint64_t files{};
  std::uint64_t lines{};
  bool operator==(const Count&) const = default;
};
struct Counts {
  Count total{};
  std::uint64_t binary_files{};
  std::uint64_t binary_bytes{};
  std::vector<Count> commits{};
  bool operator==(const Counts&) const = default;
};
Counts count(std::span<const ChangedFile> files, const Plan& planned);
namespace plan_detail {
enum class Place { first, middle, last };
using Graph = std::vector<std::vector<std::uint32_t>>;
inline auto indexes(std::size_t first, std::size_t end) {
  return std::views::iota(static_cast<std::uint32_t>(first), static_cast<std::uint32_t>(end));
}
inline auto indexes(std::size_t count) { return indexes(0, count); }
inline std::vector<std::uint32_t> index_list(std::size_t count) {
  const auto all = indexes(count);
  return {all.begin(), all.end()};
}
std::string folder_of(std::string_view path);
bool added(const FileDiff& diff);
bool deleted(const FileDiff& diff);
bool brings_path(const FileDiff& diff);
auto inside(auto& paths, const std::string& folder) {
  return std::ranges::subrange(paths.lower_bound(folder + "/"), paths.lower_bound(folder + "0"));
}
Place place_of(const ChangedFile& file);
void unite(std::span<std::uint32_t> group, std::uint32_t one, std::uint32_t other);
void flatten(std::span<std::uint32_t> group);
std::vector<std::uint32_t> path_groups(std::span<const ChangedFile> files, std::size_t nodes);
bool is_test(const ChangedFile& file);
std::vector<std::optional<std::uint32_t>> assets_of(std::span<const ChangedFile> files);
struct Joins {
  std::vector<std::uint32_t> into{};
  Graph hubs{};
};
Joins joins_of(std::span<const ChangedFile> files, std::vector<std::uint32_t>& group,
               const Graph& imports, const Graph& next);
void reroute(const Joins& joins, Graph& next, std::vector<std::uint32_t>& group);
void split_hubs(Graph& next, std::vector<std::uint32_t>& group, std::size_t files);
std::vector<std::uint32_t> commit_numbers(std::span<const ChangedFile> files,
                                          std::span<const std::string> sample);
}
}
