#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <numeric>
#include <ranges>
#include <span>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
std::vector<std::uint32_t> path_order(std::span<const FileDiff> files) {
  std::vector<std::uint32_t> order(files.size());
  std::iota(order.begin(), order.end(), std::uint32_t{0});
  std::ranges::stable_sort(
      order, std::ranges::less{},
      [files](std::uint32_t at) -> const std::string& { return files[at].new_path; });
  return order;
}

void unite(std::span<std::uint32_t> group, std::uint32_t one, std::uint32_t other) {
  const std::uint32_t from = std::max(group[one], group[other]);
  const std::uint32_t to = std::min(group[one], group[other]);
  std::ranges::replace(group, from, to);
}

std::vector<std::uint32_t> path_groups(std::span<const FileDiff> files) {
  std::multimap<std::string, std::uint32_t> paths;
  std::uint32_t at = 0;
  for (const FileDiff& file : files) {
    paths.emplace(file.old_path, at);
    paths.emplace(file.new_path, at);
    ++at;
  }
  std::vector<std::uint32_t> group(files.size());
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

std::vector<std::uint32_t> hunk_commits(std::span<const FileDiff> files,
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
  for (const FileDiff& file : files) {
    hunk_commit.insert(hunk_commit.end(), file.hunks.size(), *commit);
    ++commit;
  }
  return hunk_commit;
}
}

Plan plan(std::span<const FileDiff> files) {
  Plan result{.commits = commits_in(path_order(files), path_groups(files)), .hunk_commit = {}};
  result.hunk_commit = hunk_commits(files, result.commits);
  return result;
}
}
