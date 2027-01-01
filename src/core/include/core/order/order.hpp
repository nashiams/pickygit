#pragma once
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
struct Links {
  plan_detail::Graph firm{};
  plan_detail::Graph yields{};
  plan_detail::Graph imported{};
};
Links links_of(std::span<const ChangedFile> files);
}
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
std::vector<std::uint32_t> finish_order(const Graph& after);
std::vector<std::uint32_t> loops_of(const Graph& next, std::span<const std::uint32_t> group);
Graph settled(const Links& links, std::span<const std::uint32_t> group);
std::array<Links, 2> rules_of(std::span<const ChangedFile> files);
Links joined(std::span<const Links> rules, std::size_t files);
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
