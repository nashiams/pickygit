#include <cstdint>
#include <span>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;

std::vector<std::vector<bool>> reach(const Graph& next, std::span<const std::uint32_t> group) {
  Graph nodes(group.size());
  for (const std::uint32_t from : indexes(group.size())) {
    for (const std::uint32_t to : next[from]) {
      nodes[group[from]].push_back(group[to]);
    }
  }
  std::vector<std::vector<bool>> seen(group.size(), std::vector<bool>(group.size()));
  for (const std::uint32_t from : indexes(group.size())) {
    std::vector<std::uint32_t> work{from};
    for (const std::uint32_t step : indexes(group.size())) {
      if (step == work.size()) {
        break;
      }
      for (const std::uint32_t to : nodes[work[step]]) {
        if (!seen[from][to]) {
          seen[from][to] = true;
          work.push_back(to);
        }
      }
    }
  }
  return seen;
}

void merge_cycles(const std::vector<std::vector<bool>>& seen, std::span<std::uint32_t> group) {
  for (const std::uint32_t node : indexes(group.size())) {
    for (const std::uint32_t other : indexes(node)) {
      if (seen[node][other] && seen[other][node]) {
        plan_detail::unite(group, node, other);
        break;
      }
    }
  }
}
}
