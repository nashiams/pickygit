#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
using plan_detail::indexes;

namespace {
std::string signs_of(const Hunk& hunk) {
  std::string signs;
  for (const std::string& line : hunk.lines) {
    if (line.starts_with('+') || line.starts_with('-')) {
      signs += line.front();
    }
  }
  return signs;
}

std::vector<std::pair<std::uint32_t, std::uint32_t>> runs_of(std::span<const std::uint32_t> lines) {
  std::vector<std::pair<std::uint32_t, std::uint32_t>> runs;
  for (const std::uint32_t line : lines) {
    if (runs.empty() || runs.back().second + 1 != line) {
      runs.emplace_back(line, line);
    }
    runs.back().second = line;
  }
  return runs;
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
        whole.signs += signs_of(hunk);
      }
    } else {
      for (const std::uint32_t hunk : indexes(hunks.size())) {
        slots.push_back(Slot{.file = at, .hunk = hunk, .signs = signs_of(hunks[hunk])});
      }
    }
  }
  return slots;
}

std::string id_of(std::span<const ChangedFile> files, std::span<const Slot> slots,
                  const Piece& piece) {
  const Slot& slot = slots[piece.slot];
  const FileDiff& diff = files[slot.file].diff;
  std::string id =
      diff.new_path + ":" + std::to_string(slot.hunk ? diff.hunks[*slot.hunk].old_start : 0);
  std::string sign = "/";
  for (const auto& [first, last] : runs_of(piece.lines)) {
    id += sign + std::to_string(first + 1);
    if (first != last) {
      id += "-" + std::to_string(last + 1);
    }
    sign = ",";
  }
  return id;
}

std::optional<Piece> piece_named(std::span<const Slot> slots,
                                 const std::map<std::string, std::uint32_t>& slot_of,
                                 std::string_view id) {
  const std::size_t slash = id.find('/', id.rfind(':'));
  const auto found = slot_of.find(std::string(id.substr(0, slash)));
  if (found == slot_of.end()) {
    return std::nullopt;
  }
  Piece piece{.slot = found->second};
  if (slash == id.npos) {
    return piece;
  }
  const Slot& slot = slots[piece.slot];
  std::uint32_t next = 1;
  for (const auto part : std::views::split(id.substr(slash + 1), ',')) {
    const std::string_view range(part.begin(), part.end());
    const std::size_t dash = range.find('-');
    const std::optional<std::uint32_t> first = diff_detail::to_number(range.substr(0, dash));
    const std::optional<std::uint32_t> last =
        dash == range.npos ? first : diff_detail::to_number(range.substr(dash + 1));
    if (!slot.hunk || first < next || last < first || last > slot.signs.size()) {
      return std::nullopt;
    }
    for (const std::uint32_t line : std::views::iota(*first - 1, *last)) {
      piece.lines.push_back(line);
    }
    next = *last + 1;
  }
  return piece.lines.empty() ? std::nullopt : std::optional<Piece>(std::move(piece));
}

Pieces pieces_of(const Plan& planned) {
  Pieces pieces;
  for (const std::uint32_t commit : indexes(planned.commits.size())) {
    pieces[Spot{.held = Held::commit, .commit = commit}];
  }
  for (const std::uint32_t slot : indexes(planned.spots.size())) {
    const std::vector<Spot>& lines = planned.spots[slot];
    for (const std::uint32_t line : indexes(lines.size())) {
      std::vector<Piece>& held = pieces[lines[line]];
      if (held.empty() || held.back().slot != slot) {
        held.push_back(Piece{.slot = slot});
      }
      if (lines.size() > 1) {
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
      tally(held[at].back(), slots[piece.slot].signs, piece);
    }
  }
  return held;
}
}
