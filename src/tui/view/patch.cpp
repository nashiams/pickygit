#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "frame/frame.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::string_view signs = " +-\\";
constexpr std::array sign_looks{Look::plain, Look::added, Look::removed, Look::muted};
constexpr std::string_view separators = " \t\r()[]{}<>,.;:=+-*&|!?~^%#@$'\"/\\";
using Ends = std::vector<std::size_t>;
using Sheet = std::vector<std::vector<Line>>;

std::size_t shared(std::string_view one, std::string_view two) {
  const auto same = static_cast<std::size_t>(std::ranges::mismatch(one, two).in1 - one.begin());
  const auto goes_on = [same](std::string_view side) {
    return same < side.size() && !separators.contains(side[same]);
  };
  return goes_on(one) || goes_on(two) ? one.substr(0, same).find_last_of(separators) + 1 : same;
}

std::vector<Span> words(std::string_view text, std::string_view other, Look base, Look changed) {
  const std::size_t head = shared(text, other);
  const std::string_view rest = text.substr(head);
  const std::string_view other_rest = other.substr(head);
  const std::size_t tail = shared(std::string(rest.rbegin(), rest.rend()),
                                  std::string(other_rest.rbegin(), other_rest.rend()));
  if (head + tail == 0) {
    return {{std::string(text), base}};
  }
  return {{std::string(text.substr(0, head)), base},
          {std::string(rest.substr(0, rest.size() - tail)), changed},
          {std::string(rest.substr(rest.size() - tail)), base}};
}

std::size_t tall(const Sheet& sheet) {
  return std::ranges::max(sheet | std::views::transform(std::ranges::size));
}

std::vector<Line> signed_lines(std::string_view sign, Look look, const std::vector<Span>& spans,
                               const Area& area) {
  std::vector<Line> lines = wrapped(spans, area.width - 1, area.height);
  for (Line& line : lines) {
    line.insert(line.begin(), Cell{});
  }
  lines.front().front() = {std::string(sign), look};
  return lines;
}

std::string header(const State& state, const PatchRow& row) {
  const Hunk& hunk = state.files[state.open].hunks[row.hunk];
  std::string text = std::format("@@ -{},{} +{},{} @@", hunk.old_start, hunk.old_count,
                                 hunk.new_start, hunk.new_count);
  if (state.from != Panel::files) {
    return text;
  }
  const std::vector<Spot>& spots = state.planned.spots[row.mark.slot];
  for (const Spot& spot : std::set<Spot>(spots.begin(), spots.end())) {
    text += spot.held == Held::commit     ? " #" + std::to_string(spot.commit + 1)
            : spot.held == Held::unplaced ? " ?"
                                          : " left out";
  }
  return text;
}

std::vector<Line> lines_of(const State& state, const PatchRow& row, const Area& area) {
  if (row.one == none) {
    const std::string text = row.head ? header(state, row) : std::string(row.extra);
    const Look look = row.head ? Look::hunk : Look::plain;
    return signed_lines(" ", Look::plain, {{text, look}}, area);
  }
  const std::vector<std::string>& lines = state.files[state.open].hunks[row.hunk].lines;
  const std::string_view text = lines[row.one];
  const std::string_view partner = row.two == none ? text : std::string_view(lines[row.two]);
  const bool unfinished = text.starts_with('\\');
  const std::size_t sign = row.seen == Seen::context && !unfinished ? 0 : signs.find(text.front());
  const bool edited = !unfinished && !partner.starts_with('\\');
  const Look look = sign_looks[sign];
  return signed_lines(signs.substr(sign, 1), look,
                      words(text.substr(1), edited ? partner.substr(1) : std::string_view{}, look,
                            row.added ? Look::new_word : Look::old_word),
                      area);
}

std::vector<Ends> entries(const std::vector<PatchRow>& rows, bool beside) {
  std::vector<Ends> out{};
  const std::size_t blank = rows.size() - 1;
  for (const std::size_t at : plan_detail::indexes(rows.size())) {
    const PatchRow& row = rows[at];
    if (row.seen == Seen::hidden || (beside && row.two < row.one)) {
      continue;
    }
    if (!beside) {
      out.push_back({at});
    } else if (row.two == none && row.one != none) {
      out.push_back(row.added ? Ends{blank, at} : Ends{at, blank});
    } else {
      out.push_back({at, at + (row.two - row.one)});
    }
  }
  return out;
}

std::vector<Line> top_of(const FileDiff& file, const Area& area, bool beside, std::size_t side) {
  const auto told = [&](const std::string& one, const std::string& two) {
    return !beside && one != two ? one + " → " + two : side == 0 ? one : two;
  };
  const bool modes = !file.old_mode.empty() && !file.new_mode.empty();
  std::vector<std::string> facts{told(file.old_path, file.new_path)};
  if (modes && file.old_mode != file.new_mode) {
    facts.push_back("mode " + told(file.old_mode, file.new_mode));
  }
  if (file.binary) {
    facts.emplace_back("binary file");
  }
  std::vector<Line> out{};
  for (const std::string& fact : facts) {
    const Look look = out.empty() ? Look::strong : Look::muted;
    const std::vector<Line> lines = signed_lines(" ", Look::plain, {{fact, look}}, area);
    out.insert(out.end(), lines.begin(), lines.end());
  }
  return out;
}

void draw(Canvas& canvas, const Area& area, std::size_t top, const std::vector<Line>& lines,
          bool here, bool picked) {
  for (std::size_t at = 0; at < lines.size() && top + at < area.height; ++at) {
    put(canvas, area.left, area.top + top + at, here ? lit(lines[at], area.width) : lines[at]);
    if (picked) {
      put(canvas, area.left - 1, area.top + top + at, {{"▌", Look::good}});
    }
  }
}
}

void patch(Canvas& canvas, const Area& area, const State& state, bool beside) {
  const bool focused = state.focus == Panel::patch;
  const std::size_t half = beside ? area.width / 2 : 0;
  std::vector<Area> sides{framed(canvas,
                                 {area.left + half, area.top, area.width - half, area.height},
                                 beside ? "New" : "Patch", {}, focused)};
  if (beside) {
    sides.insert(sides.begin(),
                 framed(canvas, {area.left, area.top, half, area.height}, "Old", {}, focused));
  }
  if (state.open >= state.files.size()) {
    return;
  }
  std::vector<PatchRow> rows = patch_rows(state);
  rows.push_back({});
  const std::vector<Ends> shown = entries(rows, beside);
  const auto here =
      std::ranges::find_if(rows, [&state](const PatchRow& row) { return at_cursor(state, row); });
  const auto cursor = static_cast<std::size_t>(here - rows.begin());
  const auto sheet_of = [&](const Ends& ends) {
    Sheet sheet{};
    for (std::size_t side = 0; side < sides.size(); ++side) {
      sheet.push_back(lines_of(state, rows[ends[side]], sides[side]));
    }
    return sheet;
  };
  Sheet top{};
  for (std::size_t side = 0; side < sides.size(); ++side) {
    top.push_back(top_of(state.files[state.open], sides[side], beside, side));
    draw(canvas, sides[side], 0, top[side], false, false);
  }
  std::size_t row = tall(top);
  const auto start = std::ranges::find_if(
      shown, [cursor](const Ends& ends) { return std::ranges::contains(ends, cursor); });
  std::size_t first = start == shown.end() ? 0 : static_cast<std::size_t>(start - shown.begin());
  for (std::size_t above = row; first > 0; --first) {
    above += tall(sheet_of(shown[first - 1]));
    if (above > (area.height - 2) * 2 / 3) {
      break;
    }
  }
  const auto tail = static_cast<std::ptrdiff_t>(area.height);
  for (const Ends& ends :
       shown | std::views::drop(static_cast<std::ptrdiff_t>(first)) | std::views::take(tail)) {
    const Sheet sheet = sheet_of(ends);
    for (std::size_t side = 0; side < sides.size(); ++side) {
      const PatchRow& each = rows[ends[side]];
      const bool picked =
          each.seen == Seen::changed && std::ranges::binary_search(state.selected, each.mark);
      draw(canvas, sides[side], row, sheet[side], focused && ends[side] == cursor, picked);
    }
    row += tall(sheet);
  }
}
}
