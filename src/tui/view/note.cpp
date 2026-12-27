#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "frame/frame.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::size_t label_width = 12;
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
}
