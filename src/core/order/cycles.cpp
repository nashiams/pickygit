#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;

namespace {
struct Frame {
  std::uint32_t node;
  std::size_t edge;
};

struct Search {
  std::vector<bool> entered;
  std::vector<Frame> path;
  std::vector<std::uint32_t> done;
};

void enter(Search& search, std::uint32_t node) {
  if (!search.entered[node]) {
    search.entered[node] = true;
    search.path.push_back(Frame{.node = node, .edge = 0});
  }
}

void finish_from(const Graph& after, Search& search, std::size_t steps) {
  for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, steps)) {
    if (search.path.empty()) {
      return;
    }
    Frame& frame = search.path.back();
    if (frame.edge == after[frame.node].size()) {
      search.done.push_back(frame.node);
      search.path.pop_back();
    } else {
      const std::uint32_t to = after[frame.node][frame.edge];
      ++frame.edge;
      enter(search, to);
    }
  }
}

std::vector<std::uint32_t> finish_order(const Graph& after) {
  std::size_t edges{};
  for (const std::vector<std::uint32_t>& out : after) {
    edges += out.size();
  }
  Search search{.entered = std::vector<bool>(after.size()), .path = {}, .done = {}};
  for (const std::uint32_t start : indexes(after.size())) {
    enter(search, start);
    finish_from(after, search, after.size() + edges);
  }
  return search.done;
}

void take(std::vector<bool>& merged, std::vector<std::uint32_t>& work, std::uint32_t node) {
  if (!merged[node]) {
    merged[node] = true;
    work.push_back(node);
  }
}
}

std::vector<std::uint32_t> loops_of(const Graph& next, std::span<const std::uint32_t> group) {
  Graph after(group.size());
  Graph before(group.size());
  for (const std::uint32_t from : indexes(group.size())) {
    for (const std::uint32_t to : next[from]) {
      after[group[from]].push_back(group[to]);
      before[group[to]].push_back(group[from]);
    }
  }
  std::vector<std::uint32_t> loop(group.begin(), group.end());
  std::vector<bool> merged(group.size());
  for (const std::uint32_t head : finish_order(after) | std::views::reverse) {
    std::vector<std::uint32_t> work;
    take(merged, work, head);
    for (const std::uint32_t step : indexes(group.size())) {
      if (step == work.size()) {
        break;
      }
      for (const std::uint32_t from : before[work[step]]) {
        take(merged, work, from);
      }
    }
    for (const std::uint32_t member : work) {
      plan_detail::unite(loop, member, head);
    }
  }
  plan_detail::flatten(loop);
  return loop;
}

void drop_cycle_closers(const Imports& imports, Graph& next, std::span<const std::uint32_t> group) {
  const std::vector<std::uint32_t> cycle = loops_of(next, group);
  for (const std::uint32_t from : indexes(imports.kept.size())) {
    std::vector<std::uint32_t>& out = next[from];
    const auto kept = out.begin() + static_cast<std::ptrdiff_t>(imports.added[from].size());
    const auto closers =
        std::ranges::remove_if(kept, kept + static_cast<std::ptrdiff_t>(imports.kept[from].size()),
                               [&](std::uint32_t to) { return cycle[to] == cycle[from]; });
    out.erase(closers.begin(), closers.end());
  }
}
}
