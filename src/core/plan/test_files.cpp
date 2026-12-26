#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/group/group.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
namespace {
constexpr auto test_suffixes = std::to_array<std::string_view>(
    {".spec.ts", ".test.ts", "_test.go", "_test.py", "_test.cpp", ".test.cpp"});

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

Graph tests_between(const std::vector<bool>& only, const Graph& next,
                    std::span<const std::uint32_t> group) {
  Graph between(next.size());
  for (const std::uint32_t from : indexes(next.size())) {
    for (const std::uint32_t to : next[from]) {
      if (only[group[to]]) {
        between[from].push_back(to);
      }
    }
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
  const bool named = (base.starts_with("test_") && base.ends_with(".py")) ||
                     std::ranges::any_of(test_suffixes, [&base](std::string_view suffix) {
                       return base.ends_with(suffix);
                     });
  return place_of(file) == Place::middle &&
         (named || within.contains("/tests/") || within.contains("/test/"));
}

Joins joins_of(std::span<const ChangedFile> files, std::span<std::uint32_t> group,
               const Graph& imports, const Graph& next) {
  const std::vector<bool> only = tests_only(files, group);
  order_detail::merge_cycles(tests_between(only, next, group), group);
  const std::vector<bool> joining = joining_of(only, imports, group);
  const auto hubs = static_cast<std::uint32_t>(next.size());
  Joins joins{.into = {}, .hubs = Graph(next.size())};
  for (const std::uint32_t from : indexes(next.size())) {
    if (only[group[from]]) {
      for (const std::uint32_t to : next[from]) {
        if (!joining[group[to]]) {
          joins.hubs[group[from]].push_back(to);
        }
        joins.hubs[group[from]].push_back(hubs + group[to]);
      }
    }
    joins.into.push_back(joining[group[from]] ? hubs + group[from] : from);
  }
  return joins;
}

void reroute(const Joins& joins, Graph& next, std::vector<std::uint32_t>& group) {
  for (const std::uint32_t from : indexes(next.size())) {
    if (joins.into[from] != from) {
      next[from].clear();
    }
    for (std::uint32_t& to : next[from]) {
      to = joins.into[to];
    }
  }
  for (const std::vector<std::uint32_t>& edges : joins.hubs) {
    group.push_back(static_cast<std::uint32_t>(next.size()));
    next.push_back(edges);
  }
}

void split_hubs(Graph& next, std::vector<std::uint32_t>& group, std::size_t files) {
  const auto size = static_cast<std::uint32_t>(next.size());
  const auto shift = static_cast<std::uint32_t>(size - files);
  for (const std::uint32_t from : indexes(files)) {
    for (std::uint32_t& to : next[from]) {
      if (to >= files && group[to] == group[from]) {
        to += shift;
      }
    }
  }
  for (const std::uint32_t hub : std::views::iota(static_cast<std::uint32_t>(files), size)) {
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
  for (const std::uint32_t hub : std::views::iota(static_cast<std::uint32_t>(files),
                                                  static_cast<std::uint32_t>(next.size()))) {
    group[hub] = hub;
  }
}

void join_tests(const Joins& joins, std::span<std::uint32_t> rank) {
  for (const std::uint32_t at : indexes(joins.into.size())) {
    rank[at] = rank[joins.into[at]];
  }
}
}
