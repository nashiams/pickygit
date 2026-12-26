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
std::string signs_of(const ChangedFile& file, const Slot& slot) {
  const std::span<const Hunk> hunks(file.diff.hunks);
  std::string signs;
  for (const Hunk& hunk : slot.hunk ? hunks.subspan(*slot.hunk, 1) : hunks) {
    for (const std::string& line : hunk.lines) {
      if (line.starts_with('+') || line.starts_with('-')) {
        signs += line.front();
      }
    }
  }
  return signs;
}

void tally(Holding& holding, const std::string& signs, const Piece& piece) {
  const auto count = [&holding](char sign) { ++(sign == '-' ? holding.removed : holding.added); };
  if (piece.lines.empty()) {
    std::ranges::for_each(signs, count);
  }
  for (const std::uint32_t line : piece.lines) {
    count(signs[line]);
  }
}
}

CommitNumbers commit_numbers(std::span<const ChangedFile> files, std::span<const Slot> slots,
                             const Plan& planned, const Pieces& pieces) {
  CommitNumbers numbers{.first = std::vector<std::uint32_t>(files.size()),
                        .last = std::vector<std::uint32_t>(files.size()),
                        .migrates = {}};
  for (const std::uint32_t at : indexes(planned.commits.size())) {
    const std::uint32_t number = at + 1;
    for (const std::uint32_t file :
         files_in(slots, pieces.at(Spot{.held = Held::commit, .commit = at}))) {
      if (numbers.last[file] == 0) {
        numbers.first[file] = number;
      }
      numbers.last[file] = number;
      if (plan_detail::place_of(files[file]) == plan_detail::Place::last &&
          !plan_detail::deleted(files[file].diff)) {
        numbers.migrates.insert(number);
      }
    }
  }
  return numbers;
}

std::vector<std::vector<Holding>> holdings(std::span<const ChangedFile> files,
                                           const Plan& planned) {
  const std::vector<Slot> slots = slots_of(files);
  std::vector<std::string> signs;
  for (const Slot& slot : slots) {
    signs.push_back(signs_of(files[slot.file], slot));
  }
  const Pieces pieces = pieces_of(planned);
  const CommitNumbers numbers = commit_numbers(files, slots, planned, pieces);
  std::vector<std::vector<Holding>> held(planned.commits.size());
  for (const std::uint32_t at : indexes(planned.commits.size())) {
    for (const Piece& piece : pieces.at(Spot{.held = Held::commit, .commit = at})) {
      const std::uint32_t file = slots[piece.slot].file;
      if (held[at].empty() || held[at].back().file != file) {
        held[at].push_back(Holding{.file = file,
                                   .added = 0,
                                   .removed = 0,
                                   .creates = numbers.first[file] == at + 1,
                                   .ends = numbers.last[file] == at + 1});
      }
      tally(held[at].back(), signs[piece.slot], piece);
    }
  }
  return held;
}
}
