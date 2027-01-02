#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
namespace pickygit::plan_detail {
struct Wants {
  std::vector<std::vector<std::uint32_t>> together{};
  std::vector<Graph> waits{};
};
std::vector<std::uint32_t> path_groups(std::span<const ChangedFile> files);
std::vector<std::uint32_t> test_groups(std::span<const ChangedFile> files);
Wants wants_of(std::span<const ChangedFile> files, const Documents& documents, const Links& links);
std::vector<std::uint32_t> groups_of(std::span<const std::vector<std::uint32_t>> together,
                                     std::size_t files);
std::vector<std::uint32_t> commit_numbers(std::span<const ChangedFile> files, const Wants& wants);
}
