#include <cstdint>
#include <span>
#include <vector>

#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
Counts count(std::span<const ChangedFile> files, const Plan& planned) {
  Counts counts;
  counts.total.files = files.size();
  for (const Slot& slot : slots_of(files)) {
    counts.total.lines += slot.signs.size();
  }
  for (const std::vector<Holding>& held : holdings(files, slots_of(files), planned)) {
    Count& commit = counts.commits.emplace_back(Count{.files = held.size(), .lines = 0});
    for (const Holding& holding : held) {
      commit.lines += holding.added + holding.removed;
    }
  }
  for (const ChangedFile& file : files) {
    if (file.binary) {
      ++counts.binary_files;
      if (!plan_detail::deleted(file.diff)) {
        counts.binary_bytes += file.new_bytes;
      }
    }
  }
  return counts;
}
}
