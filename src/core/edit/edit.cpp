#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
using plan_detail::indexes;

namespace {
void unreview(Plan& plan, const Spot& spot) {
  if (spot.held == Held::commit) {
    plan.commits[spot.commit].reviewed = false;
  }
}

void renumber(Plan& plan, const auto& to) {
  for (std::vector<Spot>& lines : plan.spots) {
    for (Spot& spot : lines) {
      spot.commit = spot.held == Held::commit ? to(spot.commit) : spot.commit;
    }
    if (std::ranges::adjacent_find(lines, std::ranges::not_equal_to{}) == lines.end()) {
      lines.resize(1);
    }
  }
}

void drop_empty(Plan& plan) {
  std::vector<bool> holds(plan.commits.size());
  for (const std::vector<Spot>& lines : plan.spots) {
    for (const Spot& spot : lines) {
      if (spot.held == Held::commit) {
        holds[spot.commit] = true;
      }
    }
  }
  std::vector<std::uint32_t> to(holds.size());
  std::uint32_t kept = 0;
  for (const std::uint32_t at : indexes(holds.size())) {
    to[at] = kept;
    kept += holds[at] ? 1U : 0U;
    if (to[at] != at) {
      plan.commits[to[at]] = std::move(plan.commits[at]);
    }
  }
  plan.commits.resize(kept);
  renumber(plan, [&to](std::uint32_t at) { return to[at]; });
}

void move_pieces(std::span<const Slot> slots, Plan& plan, std::span<const Piece> pieces,
                 const Spot& to) {
  for (const Piece& piece : pieces) {
    std::vector<Spot>& lines = plan.spots[piece.slot];
    lines.resize(std::max(lines.size(), slots[piece.slot].signs.size()), Spot(lines[0]));
    const auto place = [&plan, &to](Spot& spot) {
      if (spot != to) {
        unreview(plan, spot);
        unreview(plan, to);
        spot = to;
      }
    };
    if (piece.lines.empty()) {
      std::ranges::for_each(lines, place);
    }
    for (const std::uint32_t line : piece.lines) {
      place(lines[line]);
    }
  }
}

std::string joined(std::initializer_list<std::string_view> texts) {
  std::string text;
  for (const std::string_view part : texts) {
    if (!part.empty()) {
      text += (text.empty() ? "" : "\n\n") + std::string(part);
    }
  }
  return text;
}

void change(Plan& plan, std::uint32_t commit, const auto& edit) {
  if (commit < plan.commits.size()) {
    edit(plan.commits[commit]);
  }
}

void perform(std::span<const Slot> slots, Plan& plan, const Move& move) {
  const bool commit = move.to.held == Held::commit;
  if (commit && move.to.commit >= plan.commits.size()) {
    return;
  }
  move_pieces(slots, plan, move.pieces, commit ? move.to : Spot{.held = move.to.held});
}

void perform(std::span<const Slot> slots, Plan& plan, const MoveToNew& move) {
  if (move.below > plan.commits.size()) {
    return;
  }
  renumber(plan, [&move](std::uint32_t at) { return at >= move.below ? at + 1 : at; });
  plan.commits.insert(plan.commits.begin() + move.below, Commit{});
  move_pieces(slots, plan, move.pieces, Spot{.held = Held::commit, .commit = move.below});
}

void perform(std::span<const Slot>, Plan& plan, const Squash& squash) {
  if (squash.commit == 0 || squash.commit >= plan.commits.size()) {
    return;
  }
  const Commit upper = plan.commits[squash.commit];
  Commit& lower = plan.commits[squash.commit - 1];
  if (!squash.keep_lower) {
    lower.body = joined({lower.body, upper.title, upper.body});
  }
  lower.note = joined({lower.note, upper.note});
  lower.comments.insert(lower.comments.end(), upper.comments.begin(), upper.comments.end());
  lower.reviewed = false;
  renumber(plan, [&squash](std::uint32_t at) { return at == squash.commit ? at - 1 : at; });
}

void perform(std::span<const Slot>, Plan& plan, const Swap& swap) {
  if (std::size_t{swap.lower} + 1 >= plan.commits.size()) {
    return;
  }
  std::swap(plan.commits[swap.lower], plan.commits[swap.lower + 1]);
  renumber(plan, [lower = swap.lower](std::uint32_t at) {
    return at == lower ? lower + 1 : at == lower + 1 ? lower : at;
  });
}

void perform(std::span<const Slot>, Plan& plan, const Reword& reword) {
  change(plan, reword.commit, [&reword](Commit& commit) {
    commit.title = reword.title;
    commit.body = reword.body;
  });
}

void perform(std::span<const Slot>, Plan& plan, const SetNote& note) {
  change(plan, note.commit, [&note](Commit& commit) { commit.note = note.note; });
}

void perform(std::span<const Slot>, Plan& plan, const AddComment& add) {
  change(plan, add.commit, [&add](Commit& commit) { commit.comments.push_back(add.comment); });
}

void perform(std::span<const Slot>, Plan& plan, const MarkReviewed& mark) {
  change(plan, mark.commit, [&mark](Commit& commit) { commit.reviewed = mark.reviewed; });
}

struct Line {
  std::string_view path{};
  std::int64_t number{};
  bool added{};
  auto operator<=>(const Line&) const = default;
};

struct Shift {
  std::string_view from{};
  std::map<std::int64_t, std::pair<std::int64_t, std::int64_t>> added{};
};

using Whole = std::array<std::string_view, 6>;

Whole whole_of(const FileDiff& diff, const auto& back) {
  return {back(diff.old_path), back(diff.new_path), diff.old_mode,
          diff.new_mode,       diff.old_id,         diff.new_id};
}

void each_line(std::span<const ChangedFile> files, std::span<const Slot> slots, const auto& visit) {
  for (const std::uint32_t slot : indexes(slots.size())) {
    if (!slots[slot].hunk) {
      continue;
    }
    const FileDiff& diff = files[slots[slot].file].diff;
    const Hunk& hunk = diff.hunks[*slots[slot].hunk];
    std::int64_t old_line = hunk.old_start;
    std::int64_t new_line = hunk.new_start;
    std::uint32_t changed = 0;
    for (const std::string& line : hunk.lines) {
      if (line.starts_with('-')) {
        visit(slot, changed++, Line{.path = diff.old_path, .number = old_line, .added = false});
      } else if (line.starts_with('+')) {
        visit(slot, changed++, Line{.path = diff.new_path, .number = new_line, .added = true});
      }
      old_line += line.starts_with('-') || line.starts_with(' ') ? 1 : 0;
      new_line += line.starts_with('+') || line.starts_with(' ') ? 1 : 0;
    }
  }
}

std::map<std::string_view, Shift> shifts_of(std::span<const FileDiff> moved) {
  std::map<std::string_view, Shift> shifts;
  for (const FileDiff& diff : moved) {
    Shift& shift = shifts[diff.new_path];
    shift.from = diff.old_path;
    for (const Hunk& hunk : diff.hunks) {
      const std::int64_t first = std::int64_t{hunk.new_start} + (hunk.new_count == 0 ? 1 : 0);
      const std::int64_t end = first + hunk.new_count;
      const std::int64_t old_end = std::int64_t{hunk.old_start} + (hunk.old_count == 0 ? 1 : 0);
      shift.added[first] = {end, old_end + hunk.old_count - end};
    }
  }
  return shifts;
}

std::optional<Line> in_old_tree(const std::map<std::string_view, Shift>& shifts, Line line) {
  const auto found = shifts.find(line.path);
  if (!line.added || found == shifts.end()) {
    return line;
  }
  const auto next = found->second.added.upper_bound(line.number);
  const auto [end, offset] = next == found->second.added.begin()
                                 ? std::pair<std::int64_t, std::int64_t>{}
                                 : std::prev(next)->second;
  if (line.number < end) {
    return std::nullopt;
  }
  line.path = found->second.from;
  line.number += offset;
  return line;
}

using Anchor = std::pair<std::uint32_t, std::uint32_t>;

void follow_comments(Plan& plan, const std::map<Anchor, Anchor>& anchors) {
  for (Commit& commit : plan.commits) {
    for (Comment& comment : commit.comments) {
      comment.on = comment.on.and_then([&anchors](const Piece& piece) -> std::optional<Piece> {
        const auto now =
            piece.lines.size() == 1 ? anchors.find({piece.slot, piece.lines[0]}) : anchors.end();
        if (now == anchors.end()) {
          return std::nullopt;
        }
        return Piece{.slot = now->second.first, .lines = {now->second.second}};
      });
    }
  }
}

void carry_out(std::span<const Slot> slots, Plan& plan, const Edit& edit) {
  std::visit([&slots, &plan](const auto& each) { perform(slots, plan, each); }, edit);
  drop_empty(plan);
}
}

Plan replayed(std::span<const Slot> slots, Plan plan, std::span<const Edit> edits) {
  for (const Edit& edit : edits) {
    carry_out(slots, plan, edit);
  }
  return plan;
}

bool record(EditHistory& history, const Step& step) {
  const bool undo = std::holds_alternative<Undo>(step);
  std::vector<Edit>& from = undo ? history.done : history.undone;
  std::vector<Edit>& to = undo ? history.undone : history.done;
  if (std::holds_alternative<Edit>(step)) {
    to.push_back(std::get<Edit>(step));
    from.clear();
  } else if (from.empty()) {
    return false;
  } else {
    to.push_back(std::move(from.back()));
    from.pop_back();
  }
  ++history.now.version;
  return true;
}

std::optional<Plan> edited(std::span<const Slot> slots, const Plan& plan, const Edit& edit) {
  Plan next = plan;
  carry_out(slots, next, edit);
  if (next == plan) {
    return std::nullopt;
  }
  return next;
}

bool take_step(std::span<const Slot> slots, EditHistory& history, const Step& step) {
  EditHistory next = history;
  if (!record(next, step)) {
    return false;
  }
  std::optional<Plan> plan = std::holds_alternative<Undo>(step)
                                 ? std::optional<Plan>(replayed(slots, next.start, next.done))
                                 : edited(slots, next.now.plan, next.done.back());
  if (!plan) {
    return false;
  }
  next.now.plan = std::move(*plan);
  history = std::move(next);
  return true;
}

Plan carried(std::span<const ChangedFile> old_files, const Plan& old_plan,
             std::span<const FileDiff> moved, std::span<const ChangedFile> new_files) {
  const std::vector<Slot> old_slots = slots_of(old_files);
  const std::vector<Slot> new_slots = slots_of(new_files);
  std::map<Line, std::pair<Spot, Anchor>> known;
  std::map<Whole, Spot> wholes;
  each_line(old_files, old_slots, [&](std::uint32_t slot, std::uint32_t at, const Line& line) {
    const std::vector<Spot>& spots = old_plan.spots[slot];
    known.emplace(line, std::pair{spots[spots.size() > 1 ? at : 0], Anchor{slot, at}});
  });
  for (const std::uint32_t slot : indexes(old_slots.size())) {
    if (!old_slots[slot].hunk) {
      wholes.emplace(whole_of(old_files[old_slots[slot].file].diff, std::identity{}),
                     old_plan.spots[slot][0]);
    }
  }
  const std::map<std::string_view, Shift> shifts = shifts_of(moved);
  const auto back = [&shifts](std::string_view path) {
    const auto found = shifts.find(path);
    return found == shifts.end() ? path : found->second.from;
  };
  Plan next{.commits = old_plan.commits, .spots = {}};
  for (const Slot& slot : new_slots) {
    const auto found =
        slot.hunk ? wholes.end() : wholes.find(whole_of(new_files[slot.file].diff, back));
    next.spots.emplace_back(std::max<std::size_t>(slot.signs.size(), 1),
                            found == wholes.end() ? Spot{.held = Held::unplaced} : found->second);
    if (found != wholes.end()) {
      wholes.erase(found);
    }
  }
  std::vector<bool> grew(new_slots.size());
  std::map<Anchor, Anchor> anchors;
  each_line(new_files, new_slots, [&](std::uint32_t slot, std::uint32_t at, const Line& line) {
    const std::optional<Line> old = in_old_tree(shifts, line);
    const auto found = old ? known.find(*old) : known.end();
    if (found == known.end()) {
      grew[slot] = true;
    } else {
      next.spots[slot][at] = found->second.first;
      anchors.emplace(found->second.second, Anchor{slot, at});
      known.erase(found);
    }
  });
  for (const auto& gone : known) {
    unreview(next, gone.second.first);
  }
  for (const auto& gone : wholes) {
    unreview(next, gone.second);
  }
  for (const std::uint32_t slot : indexes(new_slots.size())) {
    if (grew[slot]) {
      std::ranges::for_each(next.spots[slot], [&next](const Spot& spot) { unreview(next, spot); });
    }
  }
  follow_comments(next, anchors);
  drop_empty(next);
  return next;
}
}
