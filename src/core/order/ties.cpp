#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <ranges>
#include <span>
#include <string>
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

std::vector<std::int64_t> dependents_of(const Graph& next, std::span<const std::uint32_t> group) {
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
    counted.push_back(slot[node]);
  }
  const auto sources = static_cast<std::uint32_t>(counted.size());
  std::vector<std::int64_t> count(size);
  constexpr std::uint32_t width = std::numeric_limits<std::uint64_t>::digits;
  for (const std::uint32_t block : indexes(sources / width + 1)) {
    const std::uint32_t first = block * width;
    std::vector<std::uint64_t> own(size);
    for (const std::uint32_t at : std::views::iota(first, sources)) {
      const std::uint32_t bit = at - first;
      own[counted[at]] = bit < width ? std::uint64_t{1} << bit : 0;
    }
    std::vector<std::uint64_t> reached(size);
    for (const std::uint32_t at : indexes(size)) {
      count[at] += std::popcount(reached[at]);
      reached[at] |= own[at];
      for (const std::uint32_t to : forward[at]) {
        reached[to] |= reached[at];
      }
    }
  }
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
            .dependents = dependents_of(next, group),
            .fresh = std::vector<bool>(files.size(), true)};
  for (const ChangedFile& file : files) {
    ties.folder.push_back(file.diff.new_path);
  }
  for (const std::uint32_t at : indexes(files.size())) {
    const std::uint32_t node = group[at];
    ties.folder[node] = std::min(ties.folder[node], files[at].diff.new_path);
    if (!plan_detail::added(files[at].diff)) {
      ties.fresh[node] = false;
    }
  }
  for (std::string& folder : ties.folder) {
    folder = plan_detail::folder_of(folder);
  }
  return ties;
}

Tie tie_of(const Ties& ties, std::uint32_t node) {
  return Tie{.fewer_dependents = -ties.dependents[node], .edit = !ties.fresh[node]};
}
}
