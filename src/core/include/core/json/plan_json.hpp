#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct SavedPlan {
  std::string base{};
  std::string tree{};
  std::uint64_t version{1};
  Plan plan{};
  bool operator==(const SavedPlan&) const = default;
};
std::string write_plan_json(std::span<const ChangedFile> files, std::span<const Slot> slots,
                            const SavedPlan& saved);
std::optional<SavedPlan> read_plan_json(std::string_view text, std::span<const ChangedFile> files);
}
