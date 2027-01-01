#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "keys/keys.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::string_view cleared = " · its ✓ cleared because it changed";
constexpr std::string_view nothing_here = "nothing to select here";
constexpr std::string_view never_deletes =
    "pickygit never deletes code. d leaves this out; it stays on disk. Press d again to do it.";
struct Place {
  std::string label{};
  Spot to{};
  bool fresh{};
};

void apply(Turn& turn, const Edit& edit, const std::string& said) {
  State& state = turn.state;
  std::optional<Plan> next = edited(state.slots, state.planned, edit);
  state.message = next ? said + " · undo: z" : "nothing changed";
  if (next) {
    std::size_t& at = state.at[nth(Panel::plan)];
    at = followed(state.slots, state.planned, *next, at);
    state.planned = std::move(*next);
    turn.action = Step{edit};
  }
}

std::optional<Mark> line_here(const State& state) {
  for (const PatchRow& row : stops(state)) {
    if (state.focus == Panel::patch && at_cursor(state, row) && row.seen == Seen::changed &&
        state.slots[row.mark.slot].hunk) {
      return row.mark;
    }
  }
  return std::nullopt;
}

bool line_mode(const State& state) { return state.by_line && state.focus == Panel::patch; }

std::vector<Mark> marks_here(const State& state) {
  std::vector<std::uint32_t> slots = scope(state);
  if (state.focus == Panel::patch) {
    const std::uint32_t here = slot_here(state);
    std::erase_if(slots, [&](std::uint32_t at) { return at != here || !shows_change(state, at); });
  } else if (state.focus == Panel::files && state.tree[state.at[nth(Panel::files)]].folder) {
    slots.clear();
  }
  std::vector<Mark> marks{};
  for (const std::uint32_t slot : slots) {
    std::ranges::copy(marks_in(state, slot), std::back_inserter(marks));
  }
  if (line_mode(state) && state.slots[slot_here(state)].hunk) {
    const std::optional<Mark> line = line_here(state);
    std::erase_if(marks, [&line](const Mark& mark) { return mark != line; });
  }
  return marks;
}

std::vector<Piece> pieces_of(const State& state, const std::vector<Mark>& marks) {
  std::vector<Piece> pieces{};
  for (const Mark& mark : marks) {
    if (pieces.empty() || pieces.back().slot != mark.slot) {
      pieces.push_back({.slot = mark.slot});
    }
    if (state.slots[mark.slot].hunk) {
      pieces.back().lines.push_back(mark.line);
    }
  }
  return pieces;
}

std::string amount(const State& state, const std::vector<Mark>& marks) {
  return line_mode(state) ? many(marks.size(), "line")
                          : many(pieces_of(state, marks).size(), "hunk");
}

std::string_view other_way(const State& state) {
  return state.by_line ? " · a switches to whole hunks" : " · a switches to single lines";
}

void toggle(State& state) {
  const std::vector<Mark> marks = marks_here(state);
  std::vector<Mark> next{};
  if (std::ranges::includes(state.selected, marks)) {
    std::ranges::set_difference(state.selected, marks, std::back_inserter(next));
  } else {
    std::ranges::set_union(state.selected, marks, std::back_inserter(next));
  }
  state.selected = std::move(next);
  state.message = marks.empty()            ? std::string(nothing_here)
                  : state.selected.empty() ? std::string("nothing selected")
                                           : amount(state, state.selected) + " selected";
  if (!marks.empty() && state.focus == Panel::patch) {
    state.message += other_way(state);
  }
}

std::vector<Mark> picked(const State& state) {
  return state.focus == Panel::plan || state.selected.empty() ? marks_here(state) : state.selected;
}

std::vector<Place> places(const State& state, const Mark& first) {
  const Spot from = spot_at(state.planned, first);
  const auto count = static_cast<std::uint32_t>(state.plan.size());
  const std::uint32_t here = from.held == Held::commit ? from.commit : count;
  const std::vector<std::uint32_t> imported =
      here < count ? state.plan[here].facts.imports : std::vector<std::uint32_t>{};
  std::vector<std::uint32_t> commits{};
  std::ranges::copy_if(plan_detail::indexes(count), std::back_inserter(commits),
                       [here](std::uint32_t commit) { return commit != here; });
  std::ranges::sort(commits, {}, [&](std::uint32_t commit) {
    return std::tuple(!std::ranges::binary_search(imported, commit),
                      std::max(commit, here) - std::min(commit, here), commit);
  });
  std::vector<Place> out{};
  for (const std::uint32_t commit : commits) {
    out.push_back({.label = "Move to " + numbered(commit) + " " + state.plan[commit].title,
                   .to = {.held = Held::commit, .commit = commit}});
  }
  const std::string fresh = here < count ? "below " + numbered(here) : std::string("on top");
  out.insert(out.begin() + static_cast<std::ptrdiff_t>(imported.size()),
             {Place{"Move to a new commit " + fresh, {.commit = here}, true},
              Place{"Move back to Files (unassigned)", {.held = Held::unplaced}, false},
              Place{"Leave out (stays uncommitted)", {.held = Held::left_out}, false}});
  return out;
}

void move_marks(Turn& turn, const std::vector<Mark>& marks, const Spot& to, bool fresh) {
  State& state = turn.state;
  const std::vector<Piece> pieces = pieces_of(state, marks);
  const std::string what = amount(state, marks);
  const bool unmarks = to.held == Held::commit && !fresh && state.plan[to.commit].reviewed;
  apply(turn, fresh ? Edit{MoveToNew{pieces, to.commit}} : Edit{Move{pieces, to}}, what);
  if (std::holds_alternative<std::monostate>(turn.action)) {
    return;
  }
  const Mark first = marks.front();
  const Spot now = spot_at(state.planned, first);
  const std::string commit = (fresh ? "a new commit, " : "") + numbered(now.commit);
  state.message = (now.held == Held::left_out
                       ? "Left out " + what + " · it stays on disk"
                       : "Moved " + what + " to " + (now.held == Held::commit ? commit : "Files")) +
                  std::string(unmarks ? cleared : "") + " · undo: z";
  state.selected.clear();
  if (now.held == Held::commit && state.from == Panel::plan) {
    state.focus = Panel::plan;
    state.at[nth(Panel::plan)] = now.commit;
    land(state, state.slots[first.slot].file, state.slots[first.slot].hunk);
  }
}

void open_places(State& state) {
  const std::vector<Mark> marks = picked(state);
  if (marks.empty()) {
    state.message = nothing_here;
    return;
  }
  Menu menu{.title = "Patch options", .key = "ctrl+p"};
  for (const Place& place : places(state, marks.front())) {
    menu.choices.push_back({"", place.label});
  }
  state.popup = std::move(menu);
}

void leave_out(Turn& turn) {
  State& state = turn.state;
  state.leaving = !state.leaving;
  if (state.leaving) {
    state.message = never_deletes;
  } else {
    move_marks(turn, picked(state), {.held = Held::left_out}, false);
  }
}

std::optional<std::uint32_t> commit_here(const State& state) {
  if (state.slots.empty()) {
    return std::nullopt;
  }
  const Mark under = line_here(state).value_or(Mark{slot_here(state), 0});
  const Spot here = viewed(state).value_or(spot_at(state.planned, under));
  return here.held == Held::commit ? std::optional(here.commit) : std::nullopt;
}

void review_commit(Turn& turn, std::uint32_t commit) {
  State& state = turn.state;
  PlanRow& row = state.plan[commit];
  row.reviewed = !row.reviewed;
  if (!row.reviewed) {
    apply(turn, MarkReviewed{commit, false}, numbered(commit) + " is not reviewed");
    return;
  }
  const std::optional<std::size_t> next = next_unreviewed(state, commit);
  const bool closely = next && state.plan[*next].facts.reading == ReadingLevel::closely;
  const std::string then = closely ? "next that changes existing code: " : "next to read: ";
  apply(turn, MarkReviewed{commit, true},
        "✓ " + numbered(commit) + " reviewed · " +
            (next ? then + numbered(*next) : "nothing left in this list"));
  if (next) {
    show_commit(state, *next);
  }
}

void shift(Turn& turn, std::uint32_t commit, std::string_view key) {
  const State& state = turn.state;
  const bool up = key == "ctrl+k";
  if (up ? commit + 1 == state.plan.size() : commit == 0) {
    turn.state.message = numbered(commit) + " has nothing " + (up ? "above it" : "below it");
    return;
  }
  const std::uint32_t to = up ? commit + 1 : commit - 1;
  if (up || key == "ctrl+j") {
    apply(turn, Swap{std::min(commit, to)},
          numbered(commit) + " moved " + (up ? "up to " : "down to ") + numbered(to));
    return;
  }
  const std::string_view unmarks = state.plan[to].reviewed ? cleared : std::string_view{};
  apply(turn, Squash{commit, key == "f"},
        numbered(commit) + " squashed into " + numbered(to) + std::string(unmarks));
}

void open_file(Turn& turn) {
  State& state = turn.state;
  const FileDiff& file = state.files[state.open];
  if (plan_detail::deleted(file)) {
    state.message = file.old_path + " is deleted, so there is nothing to open";
    return;
  }
  std::uint64_t line = 1;
  if (!file.hunks.empty()) {
    const Hunk& hunk = file.hunks[state.hunk];
    const auto before = std::ranges::count_if(
        hunk.lines | std::views::take(static_cast<std::ptrdiff_t>(state.at[nth(Panel::patch)])),
        [](const std::string& each) { return each.front() == ' ' || each.front() == '+'; });
    line = std::max(line, hunk.new_start + static_cast<std::uint64_t>(before));
  }
  turn.action = OpenFile{file.new_path, line};
}
}

void move_to(Turn& turn, std::size_t place) {
  const std::vector<Mark> marks = picked(turn.state);
  const Place chosen = places(turn.state, marks.front())[place];
  move_marks(turn, marks, chosen.to, chosen.fresh);
}

void answer(Turn& turn, const Prompt& prompt) {
  const std::uint32_t commit = commit_here(turn.state).value();
  if (prompt.key == "r") {
    apply(turn, Reword{commit, prompt.text, turn.state.planned.commits[commit].body},
          numbered(commit) + " reworded");
    return;
  }
  const std::optional<Piece> on = line_here(turn.state).transform([](const Mark& mark) {
    return Piece{.slot = mark.slot, .lines = {mark.line}};
  });
  apply(turn, AddComment{commit, Comment{.text = prompt.text, .on = on}},
        "commented on " + std::string(on ? "a line of " : "") + numbered(commit));
}

bool pick(Turn& turn, std::string_view key) {
  State& state = turn.state;
  if (state.slots.empty()) {
    return false;
  }
  if (key == "space") {
    toggle(state);
  } else if (key == "ctrl+p") {
    open_places(state);
  } else if (key == "d") {
    leave_out(turn);
  } else if (key == "a" && !state.slots[slot_here(state)].hunk) {
    state.message = "this file moves as a whole";
  } else if (key == "a") {
    state.by_line = !state.by_line;
    state.message =
        (state.by_line ? "single lines" : "whole hunks") + std::string(other_way(state));
  } else if (key == "e") {
    open_file(turn);
  } else {
    return false;
  }
  return true;
}

void change(Turn& turn, std::string_view key) {
  State& state = turn.state;
  const std::optional<std::uint32_t> here = commit_here(state);
  if (key == "q") {
    turn.action = Quit{};
  } else if (key == "z" || key == "Z") {
    turn.action = key == "z" ? Step{Undo{}} : Step{Redo{}};
    state.message = key == "z" ? undone : redone;
  } else if (key == "m") {
    state.message = "apply comes in 0.3.0; nothing is written yet";
  } else if (!here) {
    state.message = state.slots.empty() ? "no uncommitted changes"
                                        : "this hunk is in no commit yet · place it: ctrl+p";
  } else if (key == "x") {
    review_commit(turn, *here);
  } else if (key == "s" || key == "f" || key == "ctrl+j" || key == "ctrl+k") {
    shift(turn, *here, key);
  } else if (key == "R") {
    turn.action = EditMessage{*here};
    state.message = numbered(*here) + " reworded · undo: z";
  } else {
    const bool title = key == "r";
    state.popup = Prompt{.title = (title ? "Reword " : "Comment on ") + numbered(*here),
                         .text = title ? state.plan[*here].title : std::string(),
                         .key = std::string(key)};
  }
}
}
