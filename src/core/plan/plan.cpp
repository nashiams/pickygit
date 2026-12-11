#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numeric>
#include <ranges>
#include <span>
#include <string>
#include <vector>

#include "core/plan/plan.hpp"

namespace pickygit {
namespace plan_detail {
bool added(const FileDiff& diff) { return diff.old_mode.empty() && !diff.new_mode.empty(); }

bool deleted(const FileDiff& diff) { return diff.new_mode.empty() && !diff.old_mode.empty(); }

namespace {
std::uint32_t root_of(std::span<std::uint32_t> group, std::uint32_t at) {
  for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, group.size())) {
    const std::uint32_t up = group[at];
    if (up == at) {
      return at;
    }
    group[at] = group[up];
    at = group[at];
  }
  return at;
}
}

void unite(std::span<std::uint32_t> group, std::uint32_t one, std::uint32_t other) {
  const std::uint32_t first = root_of(group, one);
  const std::uint32_t second = root_of(group, other);
  group[std::max(first, second)] = std::min(first, second);
}

void flatten(std::span<std::uint32_t> group) {
  for (std::uint32_t& root : group) {
    root = group[root];
  }
}

std::vector<std::uint32_t> path_groups(std::span<const ChangedFile> files, std::size_t nodes) {
  std::multimap<std::string, std::uint32_t> paths;
  std::uint32_t at = 0;
  for (const ChangedFile& file : files) {
    paths.emplace(file.diff.old_path, at);
    paths.emplace(file.diff.new_path, at);
    ++at;
  }
  std::vector<std::uint32_t> group(nodes);
  std::iota(group.begin(), group.end(), std::uint32_t{});
  for (const auto& [path, owner] : paths) {
    for (const auto& inside :
         std::ranges::subrange(paths.lower_bound(path + "/"), paths.lower_bound(path + "0"))) {
      unite(group, owner, inside.second);
    }
  }
  return group;
}

std::vector<Commit> commits_in(std::span<const std::uint32_t> order,
                               std::span<const std::uint32_t> group) {
  std::vector<Commit> commits;
  std::map<std::uint32_t, std::size_t> commit_of;
  for (const std::uint32_t at : order) {
    const auto [slot, added] = commit_of.try_emplace(group[at], commits.size());
    if (added) {
      commits.emplace_back();
    }
    commits[slot->second].files.push_back(at);
  }
  return commits;
}
}

namespace {
std::vector<std::uint32_t> hunk_commits(std::span<const ChangedFile> files,
                                        const std::vector<Commit>& commits) {
  std::vector<std::uint32_t> commit_of(files.size());
  std::uint32_t number = 0;
  for (const Commit& commit : commits) {
    for (const std::uint32_t at : commit.files) {
      commit_of[at] = number;
    }
    ++number;
  }
  std::vector<std::uint32_t> hunk_commit;
  auto commit = commit_of.cbegin();
  for (const ChangedFile& file : files) {
    hunk_commit.insert(hunk_commit.end(), file.diff.hunks.size(), *commit);
    ++commit;
  }
  return hunk_commit;
}
}

Plan plan(std::span<const ChangedFile> files) {
  Plan result{.commits = plan_detail::place_commits(files), .hunk_commit = {}};
  result.hunk_commit = hunk_commits(files, result.commits);
  return result;
}
}
