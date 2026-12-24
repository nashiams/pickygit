#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
using plan_detail::indexes;

namespace {
std::uint32_t changed_lines(const Hunk& hunk) {
  return static_cast<std::uint32_t>(std::ranges::count_if(hunk.lines, [](const std::string& line) {
    return line.starts_with('+') || line.starts_with('-');
  }));
}
}

std::vector<Slot> slots_of(std::span<const ChangedFile> files) {
  std::vector<Slot> slots;
  for (const std::uint32_t at : indexes(files.size())) {
    const ChangedFile& file = files[at];
    const std::vector<Hunk>& hunks = file.diff.hunks;
    if (file.binary) {
      slots.push_back(Slot{.file = at});
    } else if (file.whole || file.link || plan_detail::is_link(file.diff.old_mode) ||
               hunks.empty()) {
      Slot& whole = slots.emplace_back(Slot{.file = at});
      for (const Hunk& hunk : hunks) {
        whole.lines += changed_lines(hunk);
      }
    } else {
      for (const std::uint32_t hunk : indexes(hunks.size())) {
        slots.push_back(Slot{.file = at, .hunk = hunk, .lines = changed_lines(hunks[hunk])});
      }
    }
  }
  return slots;
}

std::string id_of(std::span<const ChangedFile> files, std::span<const Slot> slots,
                  const Piece& piece) {
  const Slot& slot = slots[piece.slot];
  const FileDiff& diff = files[slot.file].diff;
  return diff.new_path + ":" + std::to_string(slot.hunk ? diff.hunks[*slot.hunk].old_start : 0);
}

Pieces pieces_of(const Plan& planned) {
  Pieces pieces;
  for (const std::uint32_t slot : indexes(planned.spots.size())) {
    const auto cut = planned.parts.find(slot);
    if (cut == planned.parts.end()) {
      pieces[planned.spots[slot]].push_back(Piece{.slot = slot});
    } else {
      for (const std::uint32_t line : indexes(cut->second.size())) {
        std::vector<Piece>& held = pieces[cut->second[line]];
        if (held.empty() || held.back().slot != slot) {
          held.push_back(Piece{.slot = slot});
        }
        held.back().lines.push_back(line);
      }
    }
  }
  return pieces;
}

std::vector<std::uint32_t> files_in(std::span<const Slot> slots, std::span<const Piece> pieces) {
  std::vector<std::uint32_t> files;
  for (const Piece& piece : pieces) {
    const std::uint32_t file = slots[piece.slot].file;
    if (files.empty() || files.back() != file) {
      files.push_back(file);
    }
  }
  return files;
}
}
