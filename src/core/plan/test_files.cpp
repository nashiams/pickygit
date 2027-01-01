#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/group/group.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
namespace {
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
}

bool is_test(const ChangedFile& file) {
  const std::string& path = file.diff.new_path;
  const std::string base = path.substr(folder_of(path).size());
  const std::string within = '/' + path;
  const bool named =
      file.language
          .transform([&base](const Language& language) {
            return std::ranges::any_of(language.tests, [&base](const TestName& name) {
              return base.starts_with(name.prefix) && base.ends_with(name.suffix);
            });
          })
          .value_or(false);
  return place_of(file) == Place::middle &&
         (named || within.contains("/tests/") || within.contains("/test/"));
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

void split_hubs(Graph& next, std::vector<std::uint32_t>& group, std::size_t files) {
  const std::size_t size = next.size();
  const auto shift = static_cast<std::uint32_t>(size - files);
  for (const std::uint32_t from : indexes(files)) {
    for (std::uint32_t& to : next[from]) {
      if (to >= files && group[to] == group[from]) {
        to += shift;
      }
    }
  }
  for (const std::uint32_t hub : indexes(files, size)) {
    std::vector<std::uint32_t> edges;
    for (const std::uint32_t to : next[hub]) {
      if (group[to] != group[hub]) {
        edges.push_back(to);
      } else if (to >= files) {
        edges.push_back(to + shift);
      }
    }
    next.push_back(std::move(edges));
  }
  group.resize(next.size());
  for (const std::uint32_t hub : indexes(files, next.size())) {
    group[hub] = hub;
  }
}
}
