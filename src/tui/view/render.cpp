#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/diff/diff.hpp"
#include "frame/frame.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
constexpr Size smallest{60, 16};
constexpr std::size_t side_by_side_from = 120;
constexpr std::array left_tenths{4UZ, 5UZ, 0UZ};
struct Offer {
  std::string_view label{};
  std::string_view key{};
};
constexpr std::array offers{Offer{"Looks right", "x"}, Offer{"Hunk in the wrong place", "enter"},
                            Offer{"Comment", "c"}, Offer{"All", "?"}};
constexpr std::array popup_offers{Offer{"Execute", "enter"}, Offer{"Close", "esc"}};
constexpr std::size_t status_rows = 6;
constexpr std::size_t least_rows = 2;
constexpr std::size_t label_width = 12;
constexpr std::size_t widest = 64;

std::vector<Span> bar(std::span<const Offer> shown) {
  std::vector<Span> spans{};
  for (const Offer& offer : shown) {
    if (!spans.empty()) {
      spans.push_back({" | ", Look::muted});
    }
    spans.push_back({offer.label, Look::plain});
    spans.push_back({": ", Look::plain});
    spans.push_back({offer.key, Look::hunk});
  }
  return spans;
}

struct Said {
  bool flagged{};
  std::string_view who{};
  std::string text{};
  Look look{};
};

std::vector<Said> said(const PlanRow& shown) {
  std::vector<Said> out{{.who = "title", .text = shown.title + (shown.draft ? " · draft" : "")}};
  for (const std::string& line : shown.facts.lines) {
    const bool first = out.size() == 1;
    out.push_back(
        {.flagged = first && shown.facts.flag, .who = first ? "pickygit" : "", .text = line});
  }
  if (!shown.problem.empty()) {
    out.push_back({.flagged = true, .text = shown.problem, .look = Look::bad});
  }
  const std::size_t yours = out.size();
  if (!shown.note.empty()) {
    out.push_back({.text = shown.note});
  }
  for (const std::string& comment : shown.comments) {
    out.push_back({.text = "comment: " + comment});
  }
  out.push_back(shown.reviewed ? Said{.text = "reviewed · x unmarks it", .look = Look::good}
                               : Said{.text = "not reviewed yet · x marks it reviewed"});
  out[yours].who = "you";
  return out;
}

std::size_t note(Canvas& canvas, const Area& area, const State& state) {
  const std::size_t at = state.at[static_cast<std::size_t>(std::to_underlying(Panel::plan))];
  if (at >= state.plan.size()) {
    return 0;
  }
  const std::size_t most = area.height / 2 - 2;
  std::vector<std::pair<Line, Line>> rows{};
  for (const Said& part : said(state.plan[at])) {
    const Line label =
        clipped({{part.flagged ? "! " : "  ", part.flagged ? Look::bad : Look::plain},
                 {part.who, Look::muted}},
                label_width);
    const std::vector<Line> lines =
        wrapped({{part.text, part.look}}, area.width - 2 - label_width, most);
    for (std::size_t line = 0; line < lines.size(); ++line) {
      rows.emplace_back(line == 0 ? label : Line{}, lines[line]);
    }
  }
  const std::size_t shown = std::min(rows.size(), most);
  const Area inner = framed(canvas, {area.left, area.top, area.width, shown + 2},
                            "Note #" + std::to_string(at + 1));
  for (std::size_t row = 0; row < shown; ++row) {
    put(canvas, inner.left, inner.top + row, rows[row].first);
    put(canvas, inner.left + label_width, inner.top + row, rows[row].second);
  }
  return shown + 2;
}

Area centred(Canvas& canvas, std::size_t rows) {
  const std::size_t width = std::min(canvas.size.width - 4, widest);
  const std::size_t height = std::min(rows + 2, canvas.size.height - 4);
  const Area area{(canvas.size.width - width) / 2, (canvas.size.height - height) / 2, width,
                  height};
  for (std::size_t top = area.top; top < area.top + area.height; ++top) {
    put(canvas, area.left, top, Line(area.width, Cell{}));
  }
  return area;
}

void shown(Canvas&, const std::monostate&) {}

void shown(Canvas& canvas, const Menu& menu) {
  const Area inner = framed(canvas, centred(canvas, menu.choices.size()), menu.title,
                            position(menu.at, menu.choices.size()), true);
  std::size_t keyed{};
  for (const Choice& choice : menu.choices) {
    keyed = std::max(keyed, choice.key.size());
  }
  listed(canvas, inner, menu.choices.size(), menu.at, true, [&](std::size_t line) {
    const Choice& choice = menu.choices[line];
    return Row{{{choice.key, Look::hunk},
                {std::string(keyed + 2 - choice.key.size(), ' '), Look::plain},
                {choice.label, Look::plain}},
               {}};
  });
}

void shown(Canvas& canvas, const Prompt& prompt) {
  const Area inner = framed(canvas, centred(canvas, 1), prompt.title, {}, true);
  const std::vector<Line> lines = wrapped({{prompt.text, Look::plain}}, inner.width - 1, none);
  put(canvas, inner.left, inner.top, lines.back());
  put(canvas, inner.left + lines.back().size(), inner.top, {{"▏", Look::good}});
}

void popup(Canvas& canvas, const State& state) {
  std::visit([&canvas](const auto& open) { shown(canvas, open); }, state.popup);
}

void sides(Canvas& canvas, const State& state, std::size_t width, std::size_t body) {
  const std::size_t free = body - status_rows;
  const std::size_t log_rows = std::max(free / 5, least_rows);
  const std::size_t file_rows = (free - log_rows) / 3;
  const std::size_t plan_rows = free - log_rows - file_rows;
  status(canvas, {0, 0, width, status_rows}, state);
  file_tree(canvas, {0, status_rows, width, file_rows}, state);
  plan_list(canvas, {0, status_rows + file_rows, width, plan_rows}, state);
  real_log(canvas, {0, status_rows + file_rows + plan_rows, width, log_rows}, state);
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
  const std::size_t left =
      size.width * left_tenths[static_cast<std::size_t>(std::to_underlying(state.view))] / 10;
  if (state.view != View::full) {
    sides(canvas, state, left, body);
  }
  const std::size_t noted = note(canvas, {left, 0, size.width - left, body}, state);
  const Area patch{left, noted, size.width - left, body - noted};
  const FileDiff nothing{};
  const FileDiff& file = state.open < state.files.size() ? state.files[state.open] : nothing;
  const bool focused = state.focus == Panel::patch;
  if (state.view == View::full && size.width >= side_by_side_from) {
    side_by_side(canvas, patch, file, focused);
  } else {
    unified(canvas, patch, file, focused);
  }
  const bool open = !std::holds_alternative<std::monostate>(state.popup);
  put(canvas, 0, body, clipped({{state.message, Look::plain}}, size.width));
  put(canvas, 0, body + 1,
      wrapped(bar(open ? std::span<const Offer>(popup_offers) : std::span<const Offer>(offers)),
              size.width, size.height)[0]);
  popup(canvas, state);
  return canvas;
}
}
}

std::string render(const State& state, Size size) {
  return tui_detail::text_of(tui_detail::drawn(state, size));
}

std::string looks(const State& state, Size size) {
  return tui_detail::looks_of(tui_detail::drawn(state, size));
}
}
