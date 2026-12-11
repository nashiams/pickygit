#pragma once
#include <cstddef>
#include <cstdint>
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
  std::vector<Import> imports{};
  std::vector<Import> old_imports{};
};
struct Commit {
  std::vector<std::uint32_t> files{};
  bool mechanical{};
  bool operator==(const Commit&) const = default;
};
struct Plan {
  std::vector<Commit> commits{};
  std::vector<std::uint32_t> hunk_commit{};
  bool operator==(const Plan&) const = default;
};
Plan plan(std::span<const ChangedFile> files);
namespace plan_detail {
enum class Place { first, middle, last };
using Graph = std::vector<std::vector<std::uint32_t>>;
inline auto indexes(std::size_t count) {
  return std::views::iota(std::uint32_t{}, static_cast<std::uint32_t>(count));
}
std::string folder_of(std::string_view path);
bool added(const FileDiff& diff);
bool deleted(const FileDiff& diff);
Place place_of(const ChangedFile& file);
void unite(std::span<std::uint32_t> group, std::uint32_t one, std::uint32_t other);
void flatten(std::span<std::uint32_t> group);
std::vector<std::uint32_t> path_groups(std::span<const ChangedFile> files, std::size_t nodes);
std::vector<Commit> commits_in(std::span<const std::uint32_t> order,
                               std::span<const std::uint32_t> group);
bool is_test(const ChangedFile& file);
struct Joins {
  std::vector<std::uint32_t> into{};
  Graph hubs{};
};
Joins joins_of(std::span<const ChangedFile> files, std::span<std::uint32_t> group,
               const Graph& imports, const Graph& next);
void reroute(const Joins& joins, Graph& next, std::vector<std::uint32_t>& group);
void split_hubs(Graph& next, std::vector<std::uint32_t>& group, std::size_t files);
void join_tests(const Joins& joins, std::span<std::uint32_t> rank);
std::vector<Commit> place_commits(std::span<const ChangedFile> files);
}
}
