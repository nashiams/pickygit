#pragma once
#include <compare>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit::order_detail {
using Graph = std::vector<std::vector<std::uint32_t>>;
struct Ties {
  std::vector<std::string> folder{};
  std::vector<std::int64_t> dependents{};
  std::vector<bool> fresh{};
};
struct Tie {
  bool elsewhere{};
  std::int64_t fewer_dependents{};
  bool edit{};
  auto operator<=>(const Tie&) const = default;
};
Graph import_edges(std::span<const ChangedFile> files);
void add_deletion_edges(std::span<const ChangedFile> files, Graph& next);
std::vector<std::vector<bool>> reach(const Graph& next, std::span<const std::uint32_t> group);
void merge_cycles(const std::vector<std::vector<bool>>& seen, std::span<std::uint32_t> group);
Ties ties_of(std::span<const ChangedFile> files, std::span<const std::uint32_t> group,
             const std::vector<std::vector<bool>>& seen);
Tie tie_of(const Ties& ties, std::uint32_t node, const std::optional<std::string>& previous);
std::vector<std::uint32_t> ranks(std::span<const ChangedFile> files, const Graph& next,
                                 std::span<const std::uint32_t> group,
                                 std::span<const plan_detail::Place> own,
                                 std::span<const std::uint32_t> placed, const Ties& ties);
}
