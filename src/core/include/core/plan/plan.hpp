#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "core/diff/diff.hpp"
namespace pickygit {
struct ChangedFile {
  FileDiff diff{};
  bool code{};
  bool binary{};
  bool link{};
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
void unite(std::span<std::uint32_t> group, std::uint32_t one, std::uint32_t other);
void flatten(std::span<std::uint32_t> group);
std::vector<std::uint32_t> path_groups(std::span<const ChangedFile> files);
std::vector<Commit> commits_in(std::span<const std::uint32_t> order,
                               std::span<const std::uint32_t> group);
std::vector<Commit> place_commits(std::span<const ChangedFile> files);
}
}
