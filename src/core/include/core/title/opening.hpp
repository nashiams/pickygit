#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/group/group.hpp"
#include "core/names/names.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct Title {
  std::string type{};
  std::string verb{};
  std::string name{};
  std::uint32_t file{};
};
std::vector<ChangedFile> with_names(std::vector<ChangedFile> files, std::span<const Texts> texts,
                                    const Sample& sample);
std::vector<std::string> openings(std::span<const ChangedFile> files, std::span<const Slot> slots,
                                  const Plan& planned, std::span<const Title> titles);
}
