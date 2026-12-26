#pragma once
#include <compare>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit::order_detail {
using plan_detail::Graph;
struct Ties {
  std::vector<std::string> folder{};
  std::vector<std::int64_t> dependents{};
  std::vector<bool> fresh{};
};
struct Tie {
  std::int64_t fewer_dependents{};
  bool edit{};
  auto operator<=>(const Tie&) const = default;
};
struct Imports {
  Graph added{};
  Graph kept{};
};
Imports import_edges(std::span<const ChangedFile> files);
Graph all_edges(const Imports& imports);
void add_deletion_edges(std::span<const ChangedFile> files, Graph& next);
void merge_cycles(const Graph& next, std::span<std::uint32_t> group);
void drop_cycle_closers(const Imports& imports, Graph& next, std::span<const std::uint32_t> group);
Ties ties_of(std::span<const ChangedFile> files, std::span<const std::uint32_t> group,
             const Graph& next);
Tie tie_of(const Ties& ties, std::uint32_t node);
std::vector<std::int64_t> reach_counts(const Graph& forward,
                                       std::span<const std::uint32_t> counted);
std::vector<std::uint32_t> ranks(std::span<const ChangedFile> files, const Graph& next,
                                 std::span<const std::uint32_t> group,
                                 std::span<const plan_detail::Place> own,
                                 std::span<const std::uint32_t> placed, const Ties& ties);
}
