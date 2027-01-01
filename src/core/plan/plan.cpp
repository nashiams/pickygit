#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/plan/phases.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace plan_detail {
bool added(const FileDiff& diff) { return diff.old_mode.empty() && !diff.new_mode.empty(); }

bool deleted(const FileDiff& diff) { return diff.new_mode.empty() && !diff.old_mode.empty(); }

bool brings_path(const FileDiff& diff) { return added(diff) || diff.old_path != diff.new_path; }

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

std::vector<std::uint32_t> path_groups(std::span<const ChangedFile> files) {
  std::multimap<std::string, std::uint32_t> paths;
  std::uint32_t at = 0;
  for (const ChangedFile& file : files) {
    paths.emplace(file.diff.old_path, at);
    paths.emplace(file.diff.new_path, at);
    ++at;
  }
  std::vector<std::uint32_t> group = index_list(files.size());
  for (const auto& [path, owner] : paths) {
    for (const auto& [within, other] : inside(paths, path)) {
      unite(group, owner, other);
    }
  }
  return group;
}
}

Plan plan(std::span<const ChangedFile> files, std::span<const std::string> sample) {
  const std::vector<std::uint32_t> commit_of =
      plan_detail::commit_numbers(files, plan_detail::wants_of(files, sample));
  Plan result;
  for (const Slot& slot : slots_of(files)) {
    const std::uint32_t commit = commit_of[slot.file];
    result.commits.resize(std::max(result.commits.size(), std::size_t{commit} + 1));
    result.spots.push_back({Spot{.held = Held::commit, .commit = commit}});
  }
  return result;
}
}
