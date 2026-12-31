#pragma once
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/trees.hpp"
namespace pickygit {
struct BothTexts {
  std::string old_text{};
  std::string new_text{};
};
struct TreeSteps {
  std::vector<TreeStep> steps{};
  std::string cannot_split{};
};
std::vector<std::uint32_t> split_files(std::span<const Slot> slots, const Plan& planned);
TreeSteps tree_steps(std::span<const ChangedFile> files, std::span<const Slot> slots,
                     const Plan& planned, const std::map<std::uint32_t, BothTexts>& texts);
}
