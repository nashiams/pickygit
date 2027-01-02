#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct OutOfOrder {
  std::uint32_t n{};
  std::uint32_t needs{};
  std::uint32_t mate{};
  bool operator==(const OutOfOrder&) const = default;
};
struct NeedsLeftOut {
  std::uint32_t n{};
  std::string hunk{};
  bool operator==(const NeedsLeftOut&) const = default;
};
struct Problems {
  std::vector<OutOfOrder> order{};
  std::vector<OutOfOrder> warnings{};
  std::vector<std::string> unplaced{};
  std::vector<NeedsLeftOut> left_out{};
  std::vector<std::string> left_out_ids{};
  bool operator==(const Problems&) const = default;
};
Problems problems(std::span<const ChangedFile> files, std::span<const Slot> slots,
                  const Plan& planned, const Links& links);
bool sound(const Problems& found);
}
