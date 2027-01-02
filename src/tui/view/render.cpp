#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "frame/frame.hpp"
#include "keys/keys.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
constexpr Size smallest{60, 16};
constexpr std::size_t side_by_side_from = 120;
constexpr std::array left_tenths{4UZ, 5UZ, 0UZ};
constexpr std::size_t tall_from = 23;
constexpr std::size_t label_width = 12;
constexpr std::size_t widest = 64;
constexpr std::size_t least_rows = 3;
constexpr std::string_view letters = " msharRAgwbc";

struct Said {
  bool flagged{};
  std::string who{};
  std::string text{};
  Look look{};
};

std::vector<Said> said(const PlanRow& shown) {
  std::vector<Said> out{{.who = "title", .text = shown.title + (shown.draft ? " · draft" : "")}};
  if (!shown.problem.empty()) {
    out.push_back({.flagged = true, .text = shown.problem, .look = Look::bad});
  }
  const std::size_t noted = out.size();
  for (const std::string& line : shown.facts.lines) {
    out.push_back({.flagged = shown.facts.flag && out.size() == noted, .text = line});
  }
  const std::size_t theirs = out.size();
  for (const auto line : std::views::split(shown.note, '\n')) {
    if (!line.empty()) {
      out.push_back({.flagged = line.front() == '!', .text{line.begin(), line.end()}});
    }
  }
  const std::size_t yours = out.size();
  for (const std::string& comment : shown.comments) {
    out.push_back({.text = "comment: " + comment});
  }
  out.push_back(shown.reviewed ? Said{.text = "reviewed · x unmarks it", .look = Look::good}
                               : Said{.text = "not reviewed yet · x marks it reviewed"});
  out[1].who = "pickygit";
  out[theirs].who = "agent";
  out[yours].who = "you";
  return out;
}

std::vector<Line> laid(const std::vector<Said>& parts, std::size_t width, std::size_t room) {
  std::vector<Line> rows{};
  for (const Said& part : parts) {
    Line label = clipped({{part.flagged ? "! " : "  ", part.flagged ? Look::bad : Look::plain},
                          {part.who, Look::muted}},
                         label_width);
    label.resize(label_width);
    const std::vector<Span> text{{part.text, part.look}};
    std::vector<Line> lines = wrapped(text, width, none, label);
    const std::size_t most = part.look == Look::bad || room == none ? room : 1;
    if (lines.size() > most) {
      lines.front().resize(label_width);
      std::ranges::copy(clipped(text, width - label_width), std::back_inserter(lines.front()));
      lines.erase(lines.begin() + 1, lines.end() - static_cast<std::ptrdiff_t>(most - 1));
    }
    std::ranges::move(lines, std::back_inserter(rows));
  }
  return rows;
}

std::size_t note(Canvas& canvas, const Area& area, const State& state) {
  const std::size_t at = state.at[nth(Panel::plan)];
  if (at >= state.plan.size() || state.from != Panel::plan) {
    return 0;
  }
  const std::size_t most = area.height / 2 - 2;
  std::vector<Said> parts = said(state.plan[at]);
  std::vector<Line> rows = laid(parts, area.width - 2, none);
  if (rows.size() > most) {
    parts.back().text += " …";
    parts.back().who = "you";
    rows = laid(parts, area.width - 2, most - 2);
    const auto last = static_cast<std::ptrdiff_t>(std::min(rows.size(), most)) - 1;
    rows.erase(rows.begin() + last, rows.end() - 1);
  }
  const Area inner =
      framed(canvas, {area.left, area.top, area.width, rows.size() + 2}, "Note " + numbered(at));
  for (std::size_t row = 0; row < rows.size(); ++row) {
    put(canvas, inner.left, inner.top + row, rows[row]);
  }
  return rows.size() + 2;
}

std::size_t box_width(const Canvas& canvas) { return std::min(canvas.size.width - 4, widest); }

void box(Canvas& canvas, std::string_view title, std::string_view footer,
         const std::vector<Line>& lines, std::size_t cursor) {
  const std::size_t width = box_width(canvas);
  const std::size_t height = std::min(lines.size() + 2, canvas.size.height - 4);
  const Area inner = framed(
      canvas, {(canvas.size.width - width) / 2, (canvas.size.height - height) / 2, width, height},
      title, footer, true);
  const std::size_t first = first_shown(cursor, lines.size(), inner.height);
  for (std::size_t row = 0; row < inner.height; ++row) {
    Line line = lines[first + row];
    line.resize(inner.width);
    put(canvas, inner.left, inner.top + row, line);
  }
}

void scrolled(Canvas& canvas, const Menu& menu, const auto& lines_of) {
  const std::size_t width = box_width(canvas) - 2;
  const std::size_t count = menu.choices.size();
  std::vector<Line> lines{};
  std::size_t cursor{};
  for (std::size_t at = 0; at < count; ++at) {
    cursor = at == menu.at ? lines.size() : cursor;
    for (const Line& line : lines_of(menu.choices[at], width)) {
      lines.push_back(at == menu.at ? lit(line, width) : line);
    }
  }
  box(canvas, menu.title, position(menu.at, count), lines, cursor);
}

void shown(Canvas&, const State&, const std::monostate&) {}

void shown(Canvas& canvas, const State&, const Menu& menu) {
  const std::size_t keyed = std::ranges::max(
      menu.choices | std::views::transform([](const Choice& each) { return each.key.size(); }));
  scrolled(canvas, menu, [keyed](const Choice& choice, std::size_t width) {
    const std::string gap(keyed + 2 - choice.key.size(), ' ');
    return std::vector<Line>{
        clipped({{choice.key, Look::hunk}, {gap + choice.label, Look::plain}}, width)};
  });
}

void shown(Canvas& canvas, const State& state, const ApplyPopup& popup) {
  scrolled(canvas, apply_list(state, popup), [](const Choice& row, std::size_t width) {
    const std::string mark = " " + row.key + (row.key.empty() ? "" : " ");
    return wrapped({{row.label, Look::plain}}, width, none, clipped({{mark, Look::plain}}, width));
  });
}

void shown(Canvas& canvas, const State&, const Prompt& prompt) {
  Line end = wrapped({{prompt.text, Look::plain}}, box_width(canvas) - 3, none).back();
  end.push_back({"▏", Look::good});
  box(canvas, prompt.title, {}, {end}, {});
}

std::vector<Span> bar(const State& state) {
  std::vector<Span> spans{};
  for (const Choice& offer : offers(state)) {
    if (!spans.empty()) {
      spans.push_back({" | ", Look::muted});
    }
    spans.push_back({offer.label + ": ", Look::plain});
    spans.push_back({offer.key, Look::hunk});
  }
  return spans;
}

void sides(Canvas& canvas, const State& state, std::size_t width, std::size_t body) {
  const std::size_t status_rows = canvas.size.height < tall_from ? least_rows : 2 * least_rows;
  const std::size_t free = body - status_rows;
  const std::size_t log_rows = std::max(free / 5, least_rows);
  const std::size_t file_rows = std::max((free - log_rows) / 3, least_rows);
  const std::size_t plan_rows = free - log_rows - file_rows;
  status(canvas, {0, 0, width, status_rows}, state);
  file_tree(canvas, {0, status_rows, width, file_rows}, state);
  plan_list(canvas, {0, status_rows + file_rows, width, plan_rows}, state);
  real_log(canvas, {0, status_rows + file_rows + plan_rows, width, log_rows}, state);
}

std::string joined(const Canvas& canvas, const auto& shown) {
  std::vector<std::string> rows(canvas.size.height);
  for (std::size_t at = 0; at < canvas.cells.size(); ++at) {
    rows[at / canvas.size.width] += shown(canvas.cells[at]);
  }
  std::string out{};
  for (const std::string& row : rows) {
    out += row.substr(0, row.find_last_not_of(' ') + 1);
    out += '\n';
  }
  return out;
}
}

Canvas drawn(const State& state, Size size) {
  Canvas canvas = blank(size);
  if (size.width < smallest.width || size.height < smallest.height) {
    const std::vector<Line> lines =
        wrapped({{"make the window bigger", Look::plain}}, size.width, size.height);
    for (std::size_t row = 0; row < lines.size(); ++row) {
      put(canvas, 0, row, lines[row]);
    }
    return canvas;
  }
  const std::size_t body = size.height - 2;
  const std::size_t left = size.width * left_tenths[nth(state.view)] / 10;
  if (state.view != View::full) {
    sides(canvas, state, left, body);
  }
  const std::size_t noted = note(canvas, {left, 0, size.width - left, body}, state);
  const bool wide = state.view == View::full && size.width >= side_by_side_from;
  patch(canvas, {left, noted, size.width - left, body - noted}, state, wide != state.flipped);
  put(canvas, 0, body, clipped({{state.message, Look::plain}}, size.width));
  put(canvas, 0, body + 1, clipped(bar(state), size.width));
  std::visit([&](const auto& open) { shown(canvas, state, open); }, state.popup);
  return canvas;
}
}

std::string render(const State& state, Size size) {
  return tui_detail::joined(
      tui_detail::drawn(state, size),
      [](const tui_detail::Cell& cell) -> const std::string& { return cell.text; });
}

std::string looks(const State& state, Size size) {
  return tui_detail::joined(tui_detail::drawn(state, size), [](const tui_detail::Cell& cell) {
    return tui_detail::letters[tui_detail::nth(cell.look)];
  });
}
}
