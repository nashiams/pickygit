#include <cstdint>
#include <span>
#include <vector>

#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
Count counted(std::span<const Slot> slots, std::span<const Piece> pieces) {
  Count count{.files = files_in(slots, pieces).size(), .lines = {}};
  for (const Piece& piece : pieces) {
    count.lines += piece.lines.empty() ? slots[piece.slot].lines : piece.lines.size();
  }
  return count;
}
}

Counts count(std::span<const ChangedFile> files, const Plan& planned) {
  const std::vector<Slot> slots = slots_of(files);
  Counts counts;
  counts.total.files = files.size();
  for (const Slot& slot : slots) {
    counts.total.lines += slot.lines;
  }
  counts.commits.resize(planned.commits.size());
  for (const auto& [spot, pieces] : pieces_of(planned)) {
    if (spot.held == Held::commit) {
      counts.commits[spot.commit] = counted(slots, pieces);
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
