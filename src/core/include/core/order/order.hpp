#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit::order_detail {
using Graph = std::vector<std::vector<std::uint32_t>>;
Graph import_edges(std::span<const ChangedFile> files);
void add_deletion_edges(std::span<const ChangedFile> files, Graph& next);
void merge_cycles(const Graph& next, std::span<std::uint32_t> group);
std::vector<std::uint32_t> ranks(std::span<const ChangedFile> files, const Graph& next,
                                 std::span<const std::uint32_t> group,
                                 std::span<const plan_detail::Place> own,
                                 std::span<const std::uint32_t> placed);
}
