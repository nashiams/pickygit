#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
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
std::vector<std::uint32_t> finish_order(const Graph& after);
std::vector<std::uint32_t> loops_of(const Graph& next, std::span<const std::uint32_t> group);
Graph settled(const Links& links, std::span<const std::uint32_t> group);
std::array<Links, 2> rules_of(std::span<const ChangedFile> files);
Links joined(std::span<const Links> rules, std::size_t files);
std::vector<std::int64_t> reach_counts(const Graph& forward,
                                       std::span<const std::uint32_t> counted);
}
