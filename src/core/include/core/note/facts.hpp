#pragma once
#include <span>
#include <string>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
struct Facts {
  std::vector<std::string> lines{};
  bool flag{};
  bool operator==(const Facts&) const = default;
};
std::vector<Facts> facts(std::span<const ChangedFile> files, const Plan& planned);
}
