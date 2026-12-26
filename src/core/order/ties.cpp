#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;

namespace {
struct Dag {
  Graph after;
  std::vector<std::uint32_t> sources;
  std::vector<std::uint32_t> order;
};

Dag dag_of(const Graph& next, std::span<const std::uint32_t> group) {
  Dag dag{.after = Graph(group.size()), .sources = {}, .order = {}};
  std::vector<std::uint32_t> waits(group.size());
  for (const std::uint32_t from : indexes(group.size())) {
    for (const std::uint32_t to : next[from]) {
      if (group[from] != group[to]) {
        if (dag.after[group[from]].empty()) {
          dag.sources.push_back(group[from]);
        }
        dag.after[group[from]].push_back(group[to]);
        ++waits[group[to]];
      }
    }
  }
  for (const std::uint32_t node : dag.sources) {
    if (waits[node] == 0) {
      dag.order.push_back(node);
    }
  }
  for (const std::uint32_t step : indexes(group.size())) {
    if (step == dag.order.size()) {
      break;
    }
    for (const std::uint32_t to : dag.after[dag.order[step]]) {
      --waits[to];
      if (waits[to] == 0) {
        dag.order.push_back(to);
      }
    }
  }
  return dag;
}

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

std::vector<std::int64_t> counts_of(const Graph& forward,
                                    const std::vector<std::vector<std::uint32_t>>& members) {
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
}

std::vector<std::int64_t> reach_counts(const Graph& forward,
                                       std::span<const std::uint32_t> counted) {
  return counts_of(forward, classes_of(forward, counted));
}

namespace {
std::vector<std::int64_t> dependents_of(const Graph& next, std::span<const std::uint32_t> group,
                                        std::size_t files) {
  const Dag dag = dag_of(next, group);
  const auto size = static_cast<std::uint32_t>(dag.order.size());
  std::vector<std::uint32_t> slot(group.size());
  for (const std::uint32_t at : indexes(size)) {
    slot[dag.order[at]] = at;
  }
  Graph forward(size);
  for (const std::uint32_t at : indexes(size)) {
    for (const std::uint32_t to : dag.after[dag.order[at]]) {
      forward[at].push_back(slot[to]);
    }
  }
  std::vector<std::uint32_t> counted;
  for (const std::uint32_t node : dag.sources) {
    if (node < files) {
      counted.push_back(slot[node]);
    }
  }
  const std::vector<std::int64_t> count = reach_counts(forward, counted);
  std::vector<std::int64_t> dependents(group.size());
  for (const std::uint32_t at : indexes(size)) {
    dependents[dag.order[at]] = count[at];
  }
  return dependents;
}
}

Ties ties_of(std::span<const ChangedFile> files, std::span<const std::uint32_t> group,
             const Graph& next) {
  Ties ties{.folder = {},
            .dependents = dependents_of(next, group, files.size()),
            .fresh = std::vector<bool>(files.size(), true)};
  std::vector<std::pair<bool, std::string>> first;
  for (const ChangedFile& file : files) {
    first.emplace_back(plan_detail::is_test(file), file.diff.new_path);
  }
  for (const std::uint32_t at : indexes(files.size())) {
    const std::uint32_t node = group[at];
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
