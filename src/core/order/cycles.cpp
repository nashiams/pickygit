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
};

void enter(Search& search, std::uint32_t node) {
  if (!search.entered[node]) {
    search.entered[node] = true;
    search.path.push_back(Frame{.node = node, .edge = 0});
  }
}

std::vector<std::uint32_t> finish_order(const Graph& after, std::size_t edges) {
  Search search{.entered = std::vector<bool>(after.size()), .path = {}};
  std::vector<std::uint32_t> done;
  for (const std::uint32_t start : indexes(after.size())) {
    enter(search, start);
    for ([[maybe_unused]] const std::size_t step :
         std::views::iota(std::size_t{}, after.size() + edges)) {
      if (search.path.empty()) {
        break;
      }
      Frame& frame = search.path.back();
      if (frame.edge == after[frame.node].size()) {
        done.push_back(frame.node);
        search.path.pop_back();
      } else {
        const std::uint32_t to = after[frame.node][frame.edge];
        ++frame.edge;
        enter(search, to);
      }
    }
  }
  return done;
}

void take(std::vector<bool>& merged, std::vector<std::uint32_t>& work, std::uint32_t node) {
  if (!merged[node]) {
    merged[node] = true;
    work.push_back(node);
  }
}
}

void merge_cycles(const Graph& next, std::span<std::uint32_t> group) {
  Graph after(group.size());
  Graph before(group.size());
  std::size_t edges{};
  for (const std::uint32_t from : indexes(group.size())) {
    for (const std::uint32_t to : next[from]) {
      after[group[from]].push_back(group[to]);
      before[group[to]].push_back(group[from]);
    }
    edges += next[from].size();
  }
  std::vector<bool> merged(group.size());
  for (const std::uint32_t head : finish_order(after, edges) | std::views::reverse) {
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
      plan_detail::unite(group, member, head);
    }
  }
  plan_detail::flatten(group);
}
}
