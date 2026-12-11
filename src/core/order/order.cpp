#include <algorithm>
#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/imports/imports.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;
using plan_detail::Place;

namespace {
std::vector<std::set<std::uint32_t>> needs_of(const Graph& next,
                                              std::span<const std::uint32_t> group,
                                              std::span<const Place> own) {
  std::vector<std::set<std::uint32_t>> needs(group.size());
  for (const std::uint32_t from : indexes(group.size())) {
    for (const std::uint32_t to : next[from]) {
      if (own[from] == Place::middle && group[to] != group[from]) {
        needs[group[from]].insert(group[to]);
      }
    }
  }
  return needs;
}

std::vector<std::uint32_t> nodes_in(std::span<const std::uint32_t> placed,
                                    std::span<const std::uint32_t> group) {
  std::vector<bool> listed(group.size());
  std::vector<std::uint32_t> nodes;
  for (const std::uint32_t at : placed) {
    if (!listed[group[at]]) {
      listed[group[at]] = true;
      nodes.push_back(group[at]);
    }
  }
  return nodes;
}
}

Graph import_edges(std::span<const ChangedFile> files) {
  std::vector<std::string> paths;
  for (const ChangedFile& file : files) {
    paths.push_back(plan_detail::deleted(file.diff) ? std::string{} : file.diff.new_path);
  }
  const PathIndex index = index_paths(paths);
  Graph next;
  for (const std::uint32_t at : indexes(files.size())) {
    next.push_back(imported(index, at, files[at].imports));
  }
  return next;
}

std::vector<std::uint32_t> ranks(const Graph& next, std::span<const std::uint32_t> group,
                                 std::span<const Place> own,
                                 std::span<const std::uint32_t> placed) {
  const std::vector<std::set<std::uint32_t>> needs = needs_of(next, group, own);
  std::vector<std::uint32_t> waits(group.size());
  std::vector<std::vector<std::uint32_t>> needed_by(group.size());
  for (const std::uint32_t node : indexes(group.size())) {
    waits[node] = static_cast<std::uint32_t>(needs[node].size());
    for (const std::uint32_t need : needs[node]) {
      needed_by[need].push_back(node);
    }
  }
  std::vector<Place> place(own.begin(), own.end());
  std::vector<std::uint32_t> left = nodes_in(placed, group);
  std::vector<std::uint32_t> rank(group.size());
  for (const std::uint32_t step : indexes(left.size())) {
    const auto best = std::ranges::min_element(left, {}, [&](std::uint32_t node) {
      return std::pair<bool, Place>(waits[node] > 0, place[node]);
    });
    rank[*best] = step;
    for (const std::uint32_t node : needed_by[*best]) {
      --waits[node];
      place[node] = std::max(place[node], place[*best]);
    }
    left.erase(best);
  }
  for (const std::uint32_t at : indexes(group.size())) {
    rank[at] = rank[group[at]];
  }
  return rank;
}
}
