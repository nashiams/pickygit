#pragma once
#include <compare>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
namespace pickygit::plan_detail {
struct Units {
  std::vector<std::uint32_t> of{};
  Graph waits{};
};
struct Routes {
  Graph next{};
  std::vector<std::uint32_t> unit{};
  std::vector<std::uint32_t> into{};
};
struct Groups {
  Graph next{};
  std::vector<std::uint32_t> loop{};
  std::vector<std::uint32_t> of{};
};
Routes routes_of(std::span<const ChangedFile> files, const Graph& imported, const Units& units);
Groups groups_of(std::span<const ChangedFile> files, Routes routes);
}
namespace pickygit::order_detail {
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
Ties ties_of(std::span<const ChangedFile> files, const plan_detail::Groups& groups);
Tie tie_of(const Ties& ties, std::uint32_t node);
std::vector<std::uint32_t> ranks(std::span<const ChangedFile> files,
                                 const plan_detail::Groups& groups,
                                 std::span<const std::uint32_t> left,
                                 std::span<const plan_detail::Place> own, const Ties& ties);
}
