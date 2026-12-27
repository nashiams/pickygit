#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/note/facts.hpp"
#include "frame/frame.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::array reading_looks{Look::muted, Look::plain, Look::warn};

std::size_t slot(Panel panel) { return static_cast<std::size_t>(std::to_underlying(panel)); }

std::vector<Span> spans_of(const std::vector<Part>& parts, bool chosen) {
  std::vector<Span> spans{};
  for (const Part& part : parts) {
    spans.push_back({part.text, chosen ? Look::chosen : part.look});
  }
  return spans;
}

Area panel(Canvas& canvas, const Area& area, const State& state, Panel shown,
           std::string_view title, std::size_t count) {
  return framed(canvas, area, title, position(state.at[slot(shown)], count), state.focus == shown);
}

std::string left_to_read(const State& state) {
  if (state.changing == 0) {
    return "nothing left that changes existing code";
  }
  const std::string verb = state.changing == 1 ? " that changes" : " that change";
  const std::string count = std::to_string(state.changing);
  return (state.reviewed == 0 ? "start with the " + count : count + " left") + verb +
         " existing code";
}

Look change_look(char change) {
  if (change == 'A') {
    return Look::added;
  }
  return change == 'D' ? Look::removed : Look::warn;
}

Row file_row(const FileRow& shown, std::size_t width) {
  const std::string indent(shown.depth * 2, ' ');
  if (shown.folder) {
    return {{{indent + "▼ " + shown.name, Look::plain}}, {}};
  }
  Row out{{{indent, Look::plain},
           {std::string(1, shown.change), change_look(shown.change)},
           {" " + shown.name, Look::plain}},
          {}};
  for (const std::uint32_t commit :
       shown.commits | std::views::take(static_cast<std::ptrdiff_t>(width))) {
    out.right.push_back(
        {(out.right.empty() ? "#" : " #") + std::to_string(commit + 1), Look::hunk});
  }
  if (shown.unplaced) {
    out.right.push_back({out.right.empty() ? "?" : " ?", Look::bad});
  }
  if (shown.left_out) {
    out.right.push_back({out.right.empty() ? "left out" : " left out", Look::muted});
  }
  return out;
}
}

std::string position(std::size_t at, std::size_t count) {
  return at < count ? std::to_string(at + 1) + " of " + std::to_string(count) : std::string{};
}

std::size_t first_shown(std::size_t at, std::size_t count, std::size_t height) {
  return std::min(at - std::min(at, height / 2), count - std::min(count, height));
}

void draw_row(Canvas& canvas, const Area& inner, std::size_t top, const Row& shown, bool chosen) {
  if (chosen) {
    put(canvas, inner.left, top, Line(inner.width, Cell{" ", Look::chosen}));
  }
  const Line end = clipped(spans_of(shown.right, chosen), inner.width / 2);
  const std::size_t room = inner.width - end.size() - (end.empty() ? 0 : 1);
  put(canvas, inner.left, top, clipped(spans_of(shown.left, chosen), room));
  put(canvas, inner.left + inner.width - end.size(), top, end);
}

void status(Canvas& canvas, const Area& area, const State& state) {
  const Area inner = framed(canvas, area, "[1]-Status", {}, state.focus == Panel::status);
  const std::string where =
      state.repo + " → " + (state.branch.empty() ? std::string("detached HEAD") : state.branch);
  const std::string counts = std::to_string(state.plan.size()) + " planned · " +
                             std::to_string(state.reviewed) + " reviewed · ";
  const std::string problem_count =
      state.problems == 0 ? std::string("no problems") : many(state.problems, "problem");
  const std::string left = left_to_read(state);
  const std::array lines{
      std::vector<Span>{{where, Look::plain}},
      std::vector<Span>{{counts, Look::plain},
                        {problem_count, state.problems == 0 ? Look::muted : Look::bad}},
      std::vector<Span>{{left, Look::plain}},
      std::vector<Span>{{"nothing is written until you apply", Look::muted}}};
  for (std::size_t top = inner.top; const std::vector<Span>& line : lines) {
    put(canvas, inner.left, top, clipped(line, inner.width));
    ++top;
  }
}

void plan_list(Canvas& canvas, const Area& area, const State& state) {
  const std::vector<PlanRow>& rows = state.plan;
  const Area inner = panel(canvas, area, state, Panel::plan, "[3]-Plan", rows.size());
  const std::string head = many(rows.size(), "commit") + " to create · nothing written yet";
  put(canvas, inner.left, inner.top, clipped({{head, Look::muted}}, inner.width));
  const std::size_t digits = std::to_string(rows.size()).size();
  const std::size_t at = state.at[slot(Panel::plan)];
  listed(canvas, {inner.left, inner.top + 1, inner.width, inner.height - 1}, rows.size(),
         rows.size() - std::min(at + 1, rows.size()), state.focus == Panel::plan,
         [&](std::size_t line) {
           const std::size_t commit = rows.size() - 1 - line;
           const PlanRow& shown = rows[commit];
           const std::string number = "#" + std::to_string(commit + 1);
           Part mark{" ", Look::plain};
           if (shown.reviewed) {
             mark = {"✓", Look::good};
           } else if (shown.facts.flag) {
             mark = {"!", Look::bad};
           }
           const Look reading =
               reading_looks[static_cast<std::size_t>(std::to_underlying(shown.facts.reading))];
           return Row{{{std::string(digits + 1 - number.size(), ' ') + number + " ", Look::muted},
                       mark,
                       {" " + shown.title, shown.problem.empty() ? Look::plain : Look::bad}},
                      {{std::to_string(shown.lines), reading}}};
         });
}

void file_tree(Canvas& canvas, const Area& area, const State& state) {
  const Area inner = panel(canvas, area, state, Panel::files, "[2]-Files", state.tree.size());
  if (state.tree.empty()) {
    if (inner.height > 0) {
      put(canvas, inner.left, inner.top,
          clipped({{"no uncommitted changes", Look::muted}}, inner.width));
    }
    return;
  }
  listed(canvas, inner, state.tree.size(), state.at[slot(Panel::files)],
         state.focus == Panel::files,
         [&](std::size_t line) { return file_row(state.tree[line], inner.width); });
}

void real_log(Canvas& canvas, const Area& area, const State& state) {
  const Area inner = panel(canvas, area, state, Panel::commits, "[4]-Commits", state.log.size());
  listed(canvas, inner, state.log.size(), state.at[slot(Panel::commits)],
         state.focus == Panel::commits, [&](std::size_t line) {
           const LogRow& shown = state.log[line];
           return Row{{{shown.id, Look::warn}, {" " + shown.subject, Look::plain}}, {}};
         });
}
}
