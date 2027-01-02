#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
struct Links {
  std::vector<plan_detail::Graph> waits{};
  std::vector<std::uint32_t> beside{};
};
}
namespace pickygit::order_detail {
using plan_detail::Graph;
using Visits = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
inline constexpr std::size_t largest_loop = 16;
Graph all_of(std::span<const Graph> steps);
Graph between(const Graph& waits, std::span<const std::uint32_t> group);
Graph reversed(const Graph& next);
Visits finish_order(const Graph& next, std::span<const std::uint32_t> starts);
std::vector<std::uint32_t> loops_of(const Graph& waits, std::span<const std::uint32_t> group);
Graph kept_of(std::span<const Graph> steps, std::span<const std::uint32_t> group);
std::vector<std::int64_t> reach_counts(const Graph& next);
std::vector<std::uint32_t> ordered(std::span<const ChangedFile> files, std::span<const Graph> steps,
                                   std::span<const std::uint32_t> together);
}
