#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <numeric>
#include <optional>
#include <set>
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
std::vector<std::uint32_t> numbers(std::size_t count) {
  std::vector<std::uint32_t> to(count);
  std::iota(to.begin(), to.end(), std::uint32_t{});
  return to;
}

void unreview(Plan& plan, const Spot& spot) {
  if (spot.held == Held::commit) {
    plan.commits[spot.commit].reviewed = false;
  }
}

std::vector<Spot> spread(std::span<const Slot> slots, const Plan& plan, std::uint32_t slot) {
  const std::vector<Spot>& lines = plan.spots[slot];
  return lines.size() > 1 ? lines : std::vector<Spot>(std::max(slots[slot].lines, 1U), lines[0]);
}

void put(Plan& plan, std::uint32_t slot, std::vector<Spot> lines) {
  if (std::ranges::adjacent_find(lines, std::ranges::not_equal_to{}) == lines.end()) {
    lines.resize(1);
  }
  plan.spots[slot] = std::move(lines);
}

void renumber(Plan& plan, std::span<const std::uint32_t> to) {
  for (const std::uint32_t slot : indexes(plan.spots.size())) {
    std::vector<Spot> lines = std::move(plan.spots[slot]);
    for (Spot& spot : lines) {
      spot.commit = spot.held == Held::commit ? to[spot.commit] : spot.commit;
    }
    put(plan, slot, std::move(lines));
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
  std::vector<Commit> kept;
  for (const std::uint32_t at : indexes(holds.size())) {
    to[at] = static_cast<std::uint32_t>(kept.size());
    if (holds[at]) {
      kept.push_back(std::move(plan.commits[at]));
    }
  }
  plan.commits = std::move(kept);
  renumber(plan, to);
}

void move_pieces(std::span<const Slot> slots, Plan& plan, std::span<const Piece> pieces,
                 const Spot& to) {
  for (const Piece& piece : pieces) {
    std::vector<Spot> lines = spread(slots, plan, piece.slot);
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
    put(plan, piece.slot, std::move(lines));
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
  std::vector<std::uint32_t> to = numbers(plan.commits.size());
  for (std::uint32_t& number : to) {
    number += number >= move.below ? 1U : 0U;
  }
  renumber(plan, to);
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
  std::vector<std::uint32_t> to = numbers(plan.commits.size());
  to[squash.commit] = squash.commit - 1;
  renumber(plan, to);
}

void perform(std::span<const Slot>, Plan& plan, const Swap& swap) {
  if (std::size_t{swap.lower} + 1 >= plan.commits.size()) {
    return;
  }
  std::swap(plan.commits[swap.lower], plan.commits[swap.lower + 1]);
  std::vector<std::uint32_t> to = numbers(plan.commits.size());
  std::swap(to[swap.lower], to[swap.lower + 1]);
  renumber(plan, to);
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
  std::set<std::int64_t> added{};
  std::map<std::int64_t, std::int64_t> after{};
};

using Whole = std::array<std::string_view, 6>;

Whole whole_of(const FileDiff& diff) {
  return {diff.old_path, diff.new_path, diff.old_mode, diff.new_mode, diff.old_id, diff.new_id};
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
      std::int64_t old_line = std::int64_t{hunk.old_start} + (hunk.old_count == 0 ? 1 : 0);
      std::int64_t new_line = std::int64_t{hunk.new_start} + (hunk.new_count == 0 ? 1 : 0);
      for (const std::string& line : hunk.lines) {
        if (line.starts_with('+')) {
          shift.added.insert(new_line);
        }
        old_line += line.starts_with('-') ? 1 : 0;
        new_line += line.starts_with('+') ? 1 : 0;
      }
      shift.after[new_line] = old_line - new_line;
    }
  }
  return shifts;
}

std::optional<Line> in_old_tree(const std::map<std::string_view, Shift>& shifts, Line line) {
  const auto found = shifts.find(line.path);
  if (!line.added || found == shifts.end()) {
    return line;
  }
  const Shift& shift = found->second;
  if (shift.added.contains(line.number)) {
    return std::nullopt;
  }
  const auto next = shift.after.upper_bound(line.number);
  line.path = shift.from;
  line.number += next == shift.after.begin() ? 0 : std::prev(next)->second;
  return line;
}

using Anchor = std::pair<std::uint32_t, std::uint32_t>;

void follow_comments(Plan& plan, const std::map<Anchor, Line>& old_lines,
                     const std::map<Line, Anchor>& now_at) {
  for (Commit& commit : plan.commits) {
    for (Comment& comment : commit.comments) {
      comment.on = comment.on.and_then([&](const Piece& piece) -> std::optional<Piece> {
        const auto old = piece.lines.size() == 1 ? old_lines.find({piece.slot, piece.lines[0]})
                                                 : old_lines.end();
        const auto now = old == old_lines.end() ? now_at.end() : now_at.find(old->second);
        if (now == now_at.end()) {
          return std::nullopt;
        }
        return Piece{.slot = now->second.first, .lines = {now->second.second}};
      });
    }
  }
}
}

Plan replayed(std::span<const Slot> slots, Plan plan, std::span<const Edit> edits) {
  for (const Edit& edit : edits) {
    std::optional<Plan> next = edited(slots, plan, edit);
    if (next) {
      plan = *std::move(next);
    }
  }
  return plan;
}

bool record(History& history, const Step& step) {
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
  std::visit([&slots, &next](const auto& each) { perform(slots, next, each); }, edit);
  drop_empty(next);
  if (next == plan) {
    return std::nullopt;
  }
  return next;
}

bool take_step(std::span<const Slot> slots, History& history, const Step& step) {
  History next = history;
  if (!record(next, step)) {
    return false;
  }
  std::optional<Plan> plan = std::holds_alternative<Undo>(step)
                                 ? std::optional<Plan>(replayed(slots, next.start, next.done))
                                 : edited(slots, next.now.plan, next.done.back());
  if (!plan) {
    return false;
  }
  next.now.plan = *std::move(plan);
  history = std::move(next);
  return true;
}

Plan carried(std::span<const ChangedFile> old_files, const Plan& old_plan,
             std::span<const FileDiff> moved, std::span<const ChangedFile> new_files) {
  const std::vector<Slot> old_slots = slots_of(old_files);
  const std::vector<Slot> new_slots = slots_of(new_files);
  std::map<Line, Spot> known;
  std::map<Anchor, Line> old_lines;
  std::map<Whole, Spot> wholes;
  each_line(old_files, old_slots, [&](std::uint32_t slot, std::uint32_t at, const Line& line) {
    const std::vector<Spot>& spots = old_plan.spots[slot];
    known.emplace(line, spots[spots.size() > 1 ? at : 0]);
    old_lines.emplace(Anchor{slot, at}, line);
  });
  for (const std::uint32_t slot : indexes(old_slots.size())) {
    if (!old_slots[slot].hunk) {
      wholes.emplace(whole_of(old_files[old_slots[slot].file].diff), old_plan.spots[slot][0]);
    }
  }
  Plan next{.commits = old_plan.commits, .spots = std::vector<std::vector<Spot>>(new_slots.size())};
  std::vector<std::vector<Spot>> places;
  for (const Slot& slot : new_slots) {
    const auto found = slot.hunk ? wholes.end() : wholes.find(whole_of(new_files[slot.file].diff));
    places.emplace_back(std::max(slot.lines, 1U),
                        found == wholes.end() ? Spot{.held = Held::unplaced} : found->second);
    if (found != wholes.end()) {
      wholes.erase(found);
    }
  }
  const std::map<std::string_view, Shift> shifts = shifts_of(moved);
  std::vector<bool> grew(new_slots.size());
  std::map<Line, Anchor> now_at;
  each_line(new_files, new_slots, [&](std::uint32_t slot, std::uint32_t at, const Line& line) {
    const std::optional<Line> old = in_old_tree(shifts, line);
    const auto found = old ? known.find(*old) : known.end();
    if (found == known.end()) {
      grew[slot] = true;
    } else {
      places[slot][at] = found->second;
      now_at.emplace(found->first, Anchor{slot, at});
      known.erase(found);
    }
  });
  for (const auto& gone : known) {
    unreview(next, gone.second);
  }
  for (const auto& gone : wholes) {
    unreview(next, gone.second);
  }
  for (const std::uint32_t slot : indexes(new_slots.size())) {
    if (grew[slot]) {
      std::ranges::for_each(places[slot], [&next](const Spot& spot) { unreview(next, spot); });
    }
    put(next, slot, std::move(places[slot]));
  }
  follow_comments(next, old_lines, now_at);
  drop_empty(next);
  return next;
}
}
