#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;

namespace {
std::vector<std::vector<std::uint32_t>> classes_of(const Graph& forward,
                                                   std::span<const std::uint32_t> counted) {
  std::map<std::vector<std::uint32_t>, std::uint32_t> class_of;
  std::vector<std::vector<std::uint32_t>> members;
  for (const std::uint32_t at : counted) {
    const auto [entry, added] =
        class_of.try_emplace(forward[at], static_cast<std::uint32_t>(members.size()));
    if (added) {
      members.emplace_back();
    }
    members[entry->second].push_back(at);
  }
  return members;
}
}

std::vector<std::int64_t> reach_counts(const Graph& forward,
                                       std::span<const std::uint32_t> counted) {
  const std::vector<std::vector<std::uint32_t>> members = classes_of(forward, counted);
  const auto size = static_cast<std::uint32_t>(forward.size());
  const auto classes = static_cast<std::uint32_t>(members.size());
  std::vector<std::int64_t> count(size);
  constexpr std::uint32_t width = std::numeric_limits<std::uint64_t>::digits;
  constexpr std::uint32_t chunk = std::numeric_limits<std::uint8_t>::digits;
  for (const std::uint32_t block : indexes(classes / width + 1)) {
    const std::uint32_t first = block * width;
    std::vector<std::uint64_t> own(size);
    std::vector<std::vector<std::int64_t>> sums(width / chunk, std::vector<std::int64_t>{0});
    for (const std::uint32_t at : std::views::iota(first, std::min(first + width, classes))) {
      for (const std::uint32_t member : members[at]) {
        own[member] = std::uint64_t{1} << (at % width);
      }
      std::vector<std::int64_t>& sum = sums[at % width / chunk];
      const auto weight = static_cast<std::int64_t>(members[at].size());
      for (const std::uint32_t value : indexes(sum.size())) {
        sum.push_back(sum[value] + weight);
      }
    }
    std::vector<std::uint64_t> reached(size);
    for (const std::uint32_t at : indexes(size)) {
      for (const std::uint32_t part : indexes(sums.size())) {
        count[at] += sums[part][static_cast<std::uint8_t>(reached[at] >> (part * chunk))];
      }
      reached[at] |= own[at];
      for (const std::uint32_t to : forward[at]) {
        reached[to] |= reached[at];
      }
    }
  }
  return count;
}

namespace {
std::vector<std::int64_t> dependents_of(const Graph& next, std::span<const std::uint32_t> group,
                                        std::size_t files) {
  Graph after(group.size());
  std::vector<bool> tied(group.size());
  for (const std::uint32_t from : indexes(group.size())) {
    for (const std::uint32_t to : next[from]) {
      if (group[from] != group[to]) {
        after[group[from]].push_back(group[to]);
        tied[group[from]] = true;
        tied[group[to]] = true;
      }
    }
  }
  std::vector<std::uint32_t> order;
  std::ranges::copy_if(finish_order(after) | std::views::reverse, std::back_inserter(order),
                       [&tied](std::uint32_t node) { return tied[node]; });
  std::vector<std::uint32_t> slot(group.size());
  std::vector<std::uint32_t> counted;
  for (const std::uint32_t at : indexes(order.size())) {
    slot[order[at]] = at;
    if (order[at] < files) {
      counted.push_back(at);
    }
  }
  Graph forward(order.size());
  for (const std::uint32_t at : indexes(order.size())) {
    for (const std::uint32_t to : after[order[at]]) {
      forward[at].push_back(slot[to]);
    }
  }
  const std::vector<std::int64_t> count = reach_counts(forward, counted);
  std::vector<std::int64_t> dependents(group.size());
  for (const std::uint32_t at : indexes(order.size())) {
    dependents[order[at]] = count[at];
  }
  return dependents;
}
}

Ties ties_of(std::span<const ChangedFile> files, const plan_detail::Groups& groups) {
  Ties ties{.folder = {},
            .dependents = dependents_of(groups.next, groups.loop, files.size()),
            .fresh = std::vector<bool>(groups.of.size(), true)};
  std::vector<std::pair<bool, std::string>> first;
  for (const ChangedFile& file : files) {
    first.emplace_back(plan_detail::is_test(file), file.diff.new_path);
  }
  first.resize(groups.of.size());
  for (const std::uint32_t at : indexes(files.size())) {
    const std::uint32_t node = groups.of[at];
    first[node] = std::min(first[node], first[at]);
    if (!plan_detail::added(files[at].diff)) {
      ties.fresh[node] = false;
    }
  }
  for (const std::pair<bool, std::string>& file : first) {
    ties.folder.push_back(plan_detail::folder_of(file.second));
  }
  return ties;
}

Tie tie_of(const Ties& ties, std::uint32_t node) {
  return Tie{.fewer_dependents = -ties.dependents[node], .edit = !ties.fresh[node]};
}
}
