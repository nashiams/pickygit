#include <algorithm>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit::tui_detail {
using plan_detail::indexes;

namespace {
bool same_but_space(std::string_view one, std::string_view two) {
  const auto solid =
      std::views::filter([](char letter) { return letter != ' ' && letter != '\t'; });
  return std::ranges::equal(one.substr(1) | solid, two.substr(1) | solid);
}

std::uint32_t slot_of(const State& state, std::size_t hunk) {
  const auto same = std::ranges::equal_range(state.slots, state.open, {}, &Slot::file);
  return static_cast<std::uint32_t>(same.begin() - state.slots.begin()) +
         (same.size() > 1 ? static_cast<std::uint32_t>(hunk) : 0);
}

Seen seen_as(char sign, const Spot& spot, const Spot& here) {
  const std::strong_ordering order = spot <=> here;
  if (std::is_eq(order)) {
    return Seen::changed;
  }
  return (sign == '+') == std::is_lt(order) ? Seen::context : Seen::hidden;
}

void hide(std::vector<PatchRow>& rows, const State& state, const Hunk& hunk) {
  for (PatchRow& row : rows) {
    if (state.loose && row.two < row.one &&
        same_but_space(hunk.lines[row.one], hunk.lines[row.two])) {
      row.seen = Seen::context;
      rows[row.two].seen = Seen::hidden;
      row.two = row.one;
    }
  }
  std::vector<bool> kept(rows.size());
  const auto sweep = [&](auto lines) {
    std::size_t gap = state.context;
    for (const std::uint32_t line : lines) {
      gap = rows[line].seen > Seen::context ? 0 : gap + 1;
      kept[line] = kept[line] || gap <= state.context;
    }
  };
  auto shown = indexes(rows.size()) | std::views::filter([&rows](std::uint32_t line) {
                 return rows[line].seen > Seen::hidden;
               });
  sweep(shown);
  sweep(shown | std::views::reverse);
  for (PatchRow& row : rows) {
    row.seen = kept[row.one] ? row.seen : Seen::hidden;
  }
}

std::vector<PatchRow> hunk_rows(const State& state, PatchRow row, const Hunk& hunk) {
  const std::optional<Spot> here = viewed(state);
  std::vector<PatchRow> rows{};
  std::vector<std::size_t> olds{};
  std::size_t joined = 0;
  std::uint32_t changed = 0;
  row.one = 0;
  for (const std::string& line : hunk.lines) {
    const char sign = line.front();
    if (sign == '+' || sign == '-') {
      row.added = sign == '+';
      row.mark.line = changed;
      row.seen = here ? seen_as(sign, spot_at(state.planned, row.mark), *here) : Seen::changed;
      ++changed;
    } else if (sign == ' ') {
      row.seen = Seen::context;
    }
    row.two = row.seen == Seen::context ? row.one : none;
    if (row.seen == Seen::changed && !row.added) {
      olds.push_back(row.one);
    } else if (row.seen == Seen::changed && joined < olds.size() &&
               (sign == '\\' || hunk.lines[olds[joined]].front() == '-')) {
      row.two = olds[joined];
      rows[olds[joined]].two = row.one;
      ++joined;
    } else {
      joined = olds.size();
    }
    rows.push_back(row);
    ++row.one;
  }
  hide(rows, state, hunk);
  return rows;
}

std::size_t first_of(const Hunk& hunk) { return hunk.new_start - (hunk.new_count == 0 ? 0U : 1U); }
}

std::vector<PatchRow> patch_rows(const State& state) {
  std::vector<PatchRow> out{};
  if (state.open >= state.files.size()) {
    return out;
  }
  const FileDiff& file = state.files[state.open];
  std::vector<std::string_view> text{};
  for (const auto line : std::views::split(std::string_view(state.text), '\n')) {
    text.emplace_back(line.begin(), line.end());
  }
  const std::size_t more = state.context - std::min(state.context, git_context);
  const auto extra = [&](std::size_t first, std::size_t end) {
    for (std::size_t line = first; line < std::min(end, text.size()); ++line) {
      out.push_back({.seen = Seen::context, .extra = text[line]});
    }
  };
  std::size_t reach = 0;
  for (std::size_t at = 0; at < file.hunks.size(); ++at) {
    const std::size_t first = first_of(file.hunks[at]);
    const std::size_t end = first + file.hunks[at].new_count;
    const PatchRow start{.hunk = at, .mark = {.slot = slot_of(state, at)}};
    const std::vector<PatchRow> rows = hunk_rows(state, start, file.hunks[at]);
    const bool changes = std::ranges::contains(rows, Seen::changed, &PatchRow::seen);
    if (changes) {
      out.push_back({.hunk = at, .mark = start.mark, .seen = Seen::context, .head = true});
      extra(std::max(reach, first - std::min(first, more)), first);
      out.insert(out.end(), rows.begin(), rows.end());
    }
    reach = changes ? end + more : end;
    const auto later = file.hunks | std::views::drop(static_cast<std::ptrdiff_t>(at + 1));
    if (!later.empty()) {
      reach = std::min(reach, first_of(later.front()));
    }
    extra(end, reach);
  }
  return out;
}

std::vector<PatchRow> stops(const State& state) {
  std::vector<PatchRow> rows = patch_rows(state);
  std::erase_if(rows,
                [](const PatchRow& row) { return row.one == none || row.seen == Seen::hidden; });
  return rows;
}

bool shows_change(const State& state, std::uint32_t slot) {
  const Slot& here = state.slots[slot];
  const std::span<const Hunk> all = state.files[here.file].hunks;
  const auto changes = [&](const Hunk& hunk) {
    return std::ranges::contains(hunk_rows(state, {.mark = {.slot = slot}}, hunk), Seen::changed,
                                 &PatchRow::seen);
  };
  return all.empty() || std::ranges::any_of(here.hunk ? all.subspan(*here.hunk, 1) : all, changes);
}

bool at_cursor(const State& state, const PatchRow& row) {
  return row.hunk == state.hunk && row.one == state.at[nth(Panel::patch)];
}

std::optional<Spot> viewed(const State& state) {
  const std::size_t at = state.at[nth(Panel::plan)];
  if (state.from != Panel::plan || at >= state.planned.commits.size()) {
    return std::nullopt;
  }
  return Spot{.held = Held::commit, .commit = static_cast<std::uint32_t>(at)};
}

Spot spot_at(const Plan& planned, const Mark& mark) {
  const std::vector<Spot>& spots = planned.spots[mark.slot];
  return spots[spots.size() > 1 ? mark.line : 0];
}

std::uint32_t slot_here(const State& state) { return slot_of(state, state.hunk); }

std::vector<std::uint32_t> scope(const State& state) {
  const std::optional<Spot> here = viewed(state);
  std::vector<std::uint32_t> shown{};
  std::ranges::copy_if(indexes(state.slots.size()), std::back_inserter(shown),
                       [&](std::uint32_t slot) {
                         return here ? std::ranges::contains(state.planned.spots[slot], *here)
                                     : state.slots[slot].file == state.open;
                       });
  return shown;
}

std::vector<Mark> marks_in(const State& state, std::uint32_t slot) {
  const std::optional<Spot> here = viewed(state);
  std::vector<Mark> marks{};
  for (std::uint32_t line = 0; line < std::max<std::size_t>(state.slots[slot].signs.size(), 1);
       ++line) {
    if (!here || spot_at(state.planned, {slot, line}) == *here) {
      marks.push_back({slot, line});
    }
  }
  return marks;
}

void land(State& state, std::size_t file, std::optional<std::size_t> hunk) {
  if (file != state.open) {
    state.text.clear();
  }
  state.open = file;
  std::vector<PatchRow> rows = stops(state);
  if (rows.empty()) {
    const bool loose = std::exchange(state.loose, false);
    rows = stops(state);
    state.loose = loose;
  }
  const auto found = std::ranges::find_if(rows, [hunk](const PatchRow& row) {
    return row.hunk >= hunk.value_or(0) && row.one != row.two;
  });
  const PatchRow to = found != rows.end() ? *found : rows.empty() ? PatchRow{} : rows.back();
  state.hunk = to.hunk;
  state.at[nth(Panel::patch)] = to.one;
}

void settle(State& state) {
  const std::optional<Spot> here = viewed(state);
  if (here && !std::ranges::contains(state.plan[here->commit].files, state.open)) {
    land(state, state.plan[here->commit].files.front());
  } else if (std::ranges::none_of(stops(state),
                                  [&](const PatchRow& row) { return at_cursor(state, row); })) {
    land(state, state.open, state.hunk);
  }
}
}
