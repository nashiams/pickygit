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

namespace {
struct Frame {
  std::uint32_t node;
  std::size_t edge;
};

struct Search {
  const Graph& next;
  std::size_t steps;
  std::vector<bool> entered;
  std::vector<Frame> path{};
  std::vector<std::uint32_t> done{};
};

Search search_of(const Graph& next) {
  std::size_t steps = next.size();
  for (const std::vector<std::uint32_t>& out : next) {
    steps += out.size();
  }
  return Search{.next = next, .steps = steps, .entered = std::vector<bool>(next.size())};
}

void enter(Search& search, std::uint32_t node) {
  if (!search.entered[node]) {
    search.entered[node] = true;
    search.path.push_back(Frame{.node = node, .edge = 0});
  }
}

std::span<const std::uint32_t> finish_from(Search& search, std::uint32_t start) {
  const std::size_t first = search.done.size();
  enter(search, start);
  for (std::size_t step = 0; step < search.steps && !search.path.empty(); ++step) {
    Frame& frame = search.path.back();
    if (frame.edge == search.next[frame.node].size()) {
      search.done.push_back(frame.node);
      search.path.pop_back();
    } else {
      const std::uint32_t to = search.next[frame.node][frame.edge];
      ++frame.edge;
      enter(search, to);
    }
  }
  return std::span(search.done).subspan(first);
}
}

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

std::vector<std::uint32_t> finish_order(const Graph& next) {
  Search search = search_of(next);
  for (const std::uint32_t start : indexes(next.size())) {
    finish_from(search, start);
  }
  return search.done;
}

std::vector<std::uint32_t> loops_of(const Graph& waits, std::span<const std::uint32_t> group) {
  const Graph next = between(waits, group);
  const Graph back = reversed(next);
  Search search = search_of(back);
  std::vector<std::uint32_t> loop(group.begin(), group.end());
  for (const std::uint32_t head : finish_order(next) | std::views::reverse) {
    for (const std::uint32_t member : finish_from(search, head)) {
      plan_detail::unite(loop, member, head);
    }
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
