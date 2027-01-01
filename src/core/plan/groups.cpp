#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/group/group.hpp"
#include "core/order/order.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
namespace {
struct Units {
  std::vector<std::uint32_t> of;
  Graph waits;
};

struct Routes {
  Graph next;
  std::vector<std::uint32_t> unit;
  std::vector<std::uint32_t> into;
};

std::vector<bool> tests_only(std::span<const ChangedFile> files,
                             std::span<const std::uint32_t> group) {
  std::vector<bool> only(group.size(), true);
  for (const std::uint32_t at : indexes(files.size())) {
    if (!is_test(files[at]) || content_file(files[at])) {
      only[group[at]] = false;
    }
  }
  return only;
}

Graph tests_between(const std::vector<bool>& only, const Units& units) {
  Graph between(units.waits.size());
  for (const std::uint32_t from : indexes(between.size())) {
    std::ranges::copy_if(units.waits[from], std::back_inserter(between[from]),
                         [&](std::uint32_t to) { return only[units.of[to]]; });
  }
  return between;
}

std::vector<bool> joining_of(const std::vector<bool>& only, const Graph& imports,
                             std::span<const std::uint32_t> group) {
  std::vector<bool> joining(group.size());
  for (const std::uint32_t from : indexes(imports.size())) {
    for (const std::uint32_t to : imports[from]) {
      if (only[group[from]] && group[to] != group[from]) {
        joining[group[from]] = true;
      }
    }
  }
  return joining;
}

Units units_of(const Wants& wants) {
  std::vector<std::uint32_t> unit = index_list(wants.links.firm.size());
  for (const std::vector<std::uint32_t>& leaders : wants.together) {
    for (const std::uint32_t at : indexes(leaders.size())) {
      unite(unit, at, leaders[at]);
    }
  }
  flatten(unit);
  Graph waits = order_detail::settled(wants.links, unit);
  return Units{.of = std::move(unit), .waits = std::move(waits)};
}

Routes routes_of(std::span<const ChangedFile> files, const Graph& imported, const Units& units) {
  const std::vector<bool> only = tests_only(files, units.of);
  Routes routes{.next = Graph(units.of.size() + units.of.size()),
                .unit = order_detail::loops_of(tests_between(only, units), units.of),
                .into = {}};
  const std::vector<bool> joining = joining_of(only, imported, routes.unit);
  const auto hubs = static_cast<std::uint32_t>(units.of.size());
  for (const std::uint32_t at : indexes(hubs)) {
    routes.into.push_back(joining[routes.unit[at]] ? hubs + routes.unit[at] : at);
  }
  for (const std::uint32_t from : indexes(hubs)) {
    for (const std::uint32_t to : units.waits[from]) {
      if (routes.into[from] == from) {
        routes.next[from].push_back(routes.into[to]);
      }
      if (only[routes.unit[from]]) {
        routes.next[hubs + routes.unit[from]].push_back(routes.into[to]);
        routes.next[hubs + routes.unit[from]].push_back(hubs + routes.unit[to]);
      }
    }
  }
  for (const std::uint32_t hub : indexes(hubs, routes.next.size())) {
    routes.unit.push_back(hub);
    routes.into.push_back(hub);
  }
  return routes;
}
}

Groups groups_of(std::span<const ChangedFile> files, const Wants& wants) {
  Routes routes = routes_of(files, wants.links.imported, units_of(wants));
  Groups groups{.next = std::move(routes.next), .loop = {}, .of = std::move(routes.into)};
  groups.loop = order_detail::loops_of(groups.next, routes.unit);
  for (const std::uint32_t at : indexes(files.size())) {
    if (groups.of[at] < files.size()) {
      groups.of[at] = groups.loop[at];
    }
    PICKYGIT_ASSERT(groups.of[groups.of[at]] == groups.of[at]);
  }
  return groups;
}
}
