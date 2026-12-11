#include <algorithm>
#include <array>
#include <cstdint>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
namespace {
constexpr auto test_suffixes = std::to_array<std::string_view>(
    {".spec.ts", ".test.ts", "_test.go", "_test.py", "_test.cpp", ".test.cpp"});

std::vector<bool> tests_only(std::span<const ChangedFile> files,
                             std::span<const std::uint32_t> group) {
  std::vector<bool> only(files.size(), true);
  for (const std::uint32_t at : indexes(files.size())) {
    if (!is_test(files[at])) {
      only[group[at]] = false;
    }
  }
  return only;
}

std::vector<std::vector<bool>> join_test_cycles(const std::vector<bool>& only, const Graph& next,
                                                std::span<std::uint32_t> group) {
  Graph between(next.size());
  for (const std::uint32_t from : indexes(next.size())) {
    for (const std::uint32_t to : next[from]) {
      if (only[group[to]]) {
        between[from].push_back(to);
      }
    }
  }
  std::vector<std::vector<bool>> seen = order_detail::reach(between, group);
  order_detail::merge_cycles(seen, group);
  return seen;
}

std::vector<bool> joining_of(const std::vector<bool>& only, const Graph& imports,
                             std::span<const std::uint32_t> group) {
  std::vector<bool> joining(imports.size());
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

Graph joins_of(std::span<const ChangedFile> files, std::span<std::uint32_t> group,
               const Graph& imports, const Graph& next) {
  const std::vector<bool> only = tests_only(files, group);
  const std::vector<std::vector<bool>> seen = join_test_cycles(only, next, group);
  const std::vector<bool> joining = joining_of(only, imports, group);
  std::vector<std::set<std::uint32_t>> targets(files.size());
  for (const std::uint32_t node : indexes(files.size())) {
    for (const std::uint32_t from : indexes(files.size())) {
      if (node == group[from] || seen[node][group[from]]) {
        for (const std::uint32_t to : next[from]) {
          if (!joining[group[to]]) {
            targets[node].insert(to);
          }
        }
      }
    }
  }
  Graph joins(files.size());
  for (const std::uint32_t at : indexes(files.size())) {
    if (joining[group[at]]) {
      joins[at].assign(targets[group[at]].begin(), targets[group[at]].end());
    }
  }
  return joins;
}

void reroute(const Graph& joins, Graph& next) {
  for (const std::uint32_t from : indexes(next.size())) {
    std::vector<std::uint32_t> kept;
    if (joins[from].empty()) {
      for (const std::uint32_t to : next[from]) {
        kept.insert(kept.end(), joins[to].begin(), joins[to].end());
        if (joins[to].empty()) {
          kept.push_back(to);
        }
      }
    }
    next[from] = kept;
  }
}

void join_tests(const Graph& joins, std::span<std::uint32_t> rank) {
  for (const std::uint32_t at : indexes(rank.size())) {
    if (!joins[at].empty()) {
      rank[at] = std::ranges::max(
          joins[at] | std::views::transform([&rank](std::uint32_t to) { return rank[to]; }));
    }
  }
}
}
