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
std::vector<std::set<std::uint32_t>> needs_of(std::span<const ChangedFile> files, const Graph& next,
                                              std::span<const std::uint32_t> group,
                                              std::span<const Place> own) {
  std::vector<bool> migrates(group.size());
  for (const std::uint32_t at : indexes(group.size())) {
    if (plan_detail::place_of(files[at]) == Place::last && !plan_detail::deleted(files[at].diff)) {
      migrates[group[at]] = true;
    }
  }
  std::vector<std::set<std::uint32_t>> needs(group.size());
  for (const std::uint32_t from : indexes(group.size())) {
    const bool counts = own[from] == Place::middle ||
                        ((plan_detail::deleted(files[from].diff) || own[from] == Place::last) &&
                         !migrates[group[from]]);
    for (const std::uint32_t to : next[from]) {
      if (counts && group[to] != group[from]) {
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

void add_deletion_edges(std::span<const ChangedFile> files, Graph& next) {
  std::vector<std::string> paths;
  for (const ChangedFile& file : files) {
    paths.push_back(plan_detail::added(file.diff) ? std::string{} : file.diff.old_path);
  }
  const PathIndex index = index_paths(paths);
  for (const std::uint32_t at : indexes(files.size())) {
    for (const std::uint32_t gone : imported(index, at, files[at].old_imports)) {
      if (plan_detail::deleted(files[gone].diff)) {
        next[gone].push_back(at);
      }
    }
  }
}

std::vector<std::uint32_t> ranks(std::span<const ChangedFile> files, const Graph& next,
                                 std::span<const std::uint32_t> group, std::span<const Place> own,
                                 std::span<const std::uint32_t> placed) {
  const std::vector<std::set<std::uint32_t>> needs = needs_of(files, next, group, own);
  std::vector<std::uint32_t> waits(group.size());
  std::vector<std::vector<std::uint32_t>> needed_by(group.size());
  for (const std::uint32_t node : indexes(group.size())) {
    waits[node] = static_cast<std::uint32_t>(needs[node].size());
    for (const std::uint32_t need : needs[node]) {
      needed_by[need].push_back(node);
    }
  }
  std::vector<Place> place(own.begin(), own.end());
  const std::vector<std::uint32_t> left = nodes_in(placed, group);
  std::vector<std::uint32_t> position(group.size());
  std::set<std::pair<Place, std::uint32_t>> ready;
  for (const std::uint32_t at : indexes(left.size())) {
    position[left[at]] = at;
    if (waits[left[at]] == 0) {
      ready.emplace(place[left[at]], at);
    }
  }
  std::vector<std::uint32_t> rank(group.size());
  for (const std::uint32_t step : indexes(left.size())) {
    const std::uint32_t node = left[ready.begin()->second];
    ready.erase(ready.begin());
    rank[node] = step;
    for (const std::uint32_t after : needed_by[node]) {
      --waits[after];
      place[after] = std::max(place[after], place[node]);
      if (waits[after] == 0) {
        ready.emplace(place[after], position[after]);
      }
    }
  }
  for (const std::uint32_t at : indexes(group.size())) {
    rank[at] = rank[group[at]];
  }
  return rank;
}
}
