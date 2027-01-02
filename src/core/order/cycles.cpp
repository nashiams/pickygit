#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <span>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;

Graph all_of(std::span<const Graph> steps) {
  Graph all;
  for (const Graph& step : steps) {
    all.resize(step.size());
    for (const std::uint32_t from : indexes(step.size())) {
      std::ranges::copy(step[from], std::back_inserter(all[from]));
    }
  }
  return all;
}

Graph between(const Graph& waits, std::span<const std::uint32_t> group) {
  Graph next(group.size());
  for (const std::uint32_t from : indexes(group.size())) {
    for (const std::uint32_t to : waits[from]) {
      if (group[from] != group[to]) {
        next[group[from]].push_back(group[to]);
      }
    }
  }
  for (std::vector<std::uint32_t>& out : next) {
    sort_once(out);
  }
  return next;
}

Graph reversed(const Graph& next) {
  Graph back(next.size());
  for (const std::uint32_t from : indexes(next.size())) {
    for (const std::uint32_t to : next[from]) {
      back[to].push_back(from);
    }
  }
  return back;
}

Visits finish_order(const Graph& next, std::span<const std::uint32_t> starts) {
  const auto edges = std::ranges::distance(next | std::views::join);
  const std::size_t steps = next.size() + static_cast<std::size_t>(edges);
  std::vector<bool> entered(next.size());
  std::vector<std::size_t> edge(next.size());
  std::vector<std::uint32_t> path;
  const auto enter = [&](std::uint32_t node) {
    if (!entered[node]) {
      entered[node] = true;
      path.push_back(node);
    }
  };
  Visits done;
  for (const std::uint32_t start : starts) {
    enter(start);
    for (std::size_t step = 0; step < steps && !path.empty(); ++step) {
      const std::uint32_t node = path.back();
      if (edge[node] == next[node].size()) {
        done.emplace_back(start, node);
        path.pop_back();
      } else {
        enter(next[node][edge[node]++]);
      }
    }
  }
  return done;
}

std::vector<std::uint32_t> loops_of(const Graph& waits, std::span<const std::uint32_t> group) {
  const Graph next = between(waits, group);
  const Visits done = finish_order(next, group);
  const auto heads = done | std::views::values | std::views::reverse;
  std::vector<std::uint32_t> loop(group.begin(), group.end());
  for (const auto& [head, member] :
       finish_order(reversed(next), std::vector<std::uint32_t>(heads.begin(), heads.end()))) {
    plan_detail::unite(loop, member, head);
  }
  plan_detail::flatten(loop);
  return loop;
}

Graph kept_of(std::span<const Graph> steps, std::span<const std::uint32_t> group) {
  Graph kept(group.size());
  for (const Graph& step : steps) {
    const std::vector<std::uint32_t> loop = loops_of(all_of(std::array{kept, step}), group);
    std::vector<std::size_t> files(loop.size());
    for (const std::uint32_t head : loop) {
      ++files[head];
    }
    for (const std::uint32_t from : indexes(step.size())) {
      for (const std::uint32_t to : step[from]) {
        if (loop[from] != loop[to] || files[loop[from]] <= largest_loop) {
          kept[from].push_back(to);
        }
      }
    }
  }
  return kept;
}
}
