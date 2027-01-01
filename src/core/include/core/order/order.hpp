#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
struct Links {
  plan_detail::Graph waits{};
  std::vector<std::uint32_t> beside{};
};
Links links_of(std::span<const ChangedFile> files);
}
namespace pickygit::order_detail {
using plan_detail::Graph;
Graph between(const Graph& waits, std::span<const std::uint32_t> group);
Graph reversed(const Graph& next);
std::vector<std::uint32_t> finish_order(const Graph& next);
std::vector<std::uint32_t> loops_of(const Graph& waits, std::span<const std::uint32_t> group);
std::vector<std::int64_t> reach_counts(const Graph& next);
std::vector<std::uint32_t> ordered(std::span<const ChangedFile> files, const Graph& waits,
                                   std::span<const std::uint32_t> together);
}
