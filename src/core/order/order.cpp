#include <algorithm>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::folder_of;
using plan_detail::indexes;
using plan_detail::migration;

namespace {
struct Key {
  bool late{};
  bool plain{};
  std::string name{};
  std::int64_t fewer_dependents{};
  bool edit{};
  std::string path{};
  std::uint32_t commit{};
  auto operator<=>(const Key&) const = default;
};

Key first_of(const std::set<Key>& keys) { return std::views::all(keys).front(); }

std::vector<Key> keys_of(std::span<const ChangedFile> files, std::span<const std::uint32_t> group,
                         std::span<const std::int64_t> dependents) {
  std::vector<std::set<std::string>> migrations(files.size());
  std::vector<std::set<std::pair<bool, std::string>>> paths(files.size());
  std::vector<bool> edits(files.size());
  for (const std::uint32_t at : indexes(files.size())) {
    const std::string& path = files[at].diff.new_path;
    paths[group[at]].emplace(files[at].test, path);
    if (migration(files[at])) {
      migrations[group[at]].insert(path.substr(folder_of(path).size()));
    }
    edits[group[at]] = edits[group[at]] || !plan_detail::added(files[at].diff);
  }
  std::vector<Key> keys(files.size());
  for (const std::uint32_t commit : group) {
    const bool plain = migrations[commit].empty();
    keys[commit] = Key{.late = !plain,
                       .plain = plain,
                       .name = plain ? std::string{} : std::views::all(migrations[commit]).front(),
                       .fewer_dependents = plain ? -dependents[commit] : 0,
                       .edit = plain && edits[commit],
                       .path = paths[commit].begin()->second,
                       .commit = commit};
  }
  return keys;
}

Graph needs_of(std::span<const ChangedFile> files, const Graph& waits,
               std::span<const std::uint32_t> group) {
  Graph needs = between(waits, group);
  for (const std::uint32_t at : indexes(files.size())) {
    if (migration(files[at]) && !plan_detail::deleted(files[at].diff)) {
      needs[group[at]].clear();
    }
  }
  return needs;
}

Graph paths_needed(std::span<const ChangedFile> files, std::span<const Graph> steps) {
  Graph needs(files.size());
  for (const Graph& by_path : steps | std::views::take(1)) {
    for (const std::uint32_t from : indexes(files.size())) {
      const FileDiff& diff = files[from].diff;
      const bool leaves = plan_detail::deleted(diff) || diff.old_path != diff.new_path;
      std::ranges::copy_if(by_path[from], std::back_inserter(needs[from]), [&](std::uint32_t to) {
        return leaves || plan_detail::brings_path(files[to].diff);
      });
    }
  }
  return needs;
}

std::vector<std::uint32_t> parts_of(const Graph& needs, std::span<const std::uint32_t> rank) {
  std::vector<std::uint32_t> part = plan_detail::index_list(rank.size());
  const std::vector<std::uint32_t> loop = loops_of(needs, part);
  std::vector<std::uint32_t> starts = part;
  std::ranges::stable_sort(starts, {}, [rank](std::uint32_t at) { return rank[at]; });
  std::map<std::uint32_t, std::uint32_t> home;
  for (const std::uint32_t at : starts) {
    home.try_emplace(loop[at], rank[at]);
  }
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> firsts;
  for (const auto& [start, at] : finish_order(needs, starts)) {
    const auto first = firsts.try_emplace({rank[start], home[loop[at]]}, at).first;
    plan_detail::unite(part, at, first->second);
  }
  plan_detail::flatten(part);
  return part;
}

std::vector<std::uint32_t> placed(std::span<const ChangedFile> files, std::span<const Graph> steps,
                                  std::span<const std::uint32_t> together) {
  const Graph waits = kept_of(steps, together);
  const std::vector<std::uint32_t> group = loops_of(waits, together);
  Graph needs = needs_of(files, waits, group);
  const Graph needed_by = reversed(needs);
  std::vector<Key> keys = keys_of(files, group, reach_counts(needs));
  std::set<Key> ready;
  std::map<std::pair<std::optional<std::string>, bool>, std::set<Key>> in_folder;
  const auto enter = [&](std::uint32_t commit) {
    ready.insert(keys[commit]);
    in_folder[{folder_of(keys[commit].path), keys[commit].late}].insert(keys[commit]);
  };
  for (const std::uint32_t at : indexes(files.size())) {
    if (group[at] == at && needs[at].empty()) {
      enter(at);
    }
  }
  std::vector<std::uint32_t> rank(files.size());
  std::optional<std::string> folder;
  for (const std::uint32_t step : indexes(files.size())) {
    if (ready.empty()) {
      break;
    }
    const Key first = first_of(ready);
    const std::set<Key>& same = in_folder[{folder, first.late}];
    const Key best = first.plain && !same.empty() ? first_of(same) : first;
    folder = folder_of(best.path);
    ready.erase(best);
    in_folder[{folder, best.late}].erase(best);
    rank[best.commit] = step;
    for (const std::uint32_t after : needed_by[best.commit]) {
      keys[after].late = keys[after].late || best.late;
      needs[after].pop_back();
      if (needs[after].empty()) {
        enter(after);
      }
    }
  }
  const auto numbers =
      group | std::views::transform([&rank](std::uint32_t commit) { return rank[commit]; });
  return {numbers.begin(), numbers.end()};
}
}

std::vector<std::uint32_t> ordered(std::span<const ChangedFile> files, std::span<const Graph> steps,
                                   std::span<const std::uint32_t> together) {
  const std::vector<std::uint32_t> rank = placed(files, steps, together);
  std::vector<Graph> levels{paths_needed(files, steps)};
  const bool in_order = std::ranges::all_of(indexes(files.size()), [&](std::uint32_t at) {
    return std::ranges::all_of(levels.front()[at], [&](auto to) { return rank[to] <= rank[at]; });
  });
  if (in_order) {
    return rank;
  }
  const std::vector<std::uint32_t> parts = parts_of(levels.front(), rank);
  std::ranges::copy(steps, std::back_inserter(levels));
  return placed(files, levels, parts);
}
}
