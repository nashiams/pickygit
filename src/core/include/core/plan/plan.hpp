#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "core/diff/diff.hpp"
namespace pickygit {
struct Commit {
  std::vector<std::uint32_t> files{};
  bool operator==(const Commit&) const = default;
};
struct Plan {
  std::vector<Commit> commits{};
  std::vector<std::uint32_t> hunk_commit{};
  bool operator==(const Plan&) const = default;
};
Plan plan(std::span<const FileDiff> files);
}
