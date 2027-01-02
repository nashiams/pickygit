#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "frame/frame.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::array reading_looks{Look::muted, Look::plain, Look::warn};

struct Row {
  std::vector<Span> left{};
  std::vector<Span> right{};
};

void listed(Canvas& canvas, const Area& inner, std::size_t count, std::size_t at, bool focused,
            const auto& row_of) {
  const std::size_t first = first_shown(at, count, inner.height);
  for (std::size_t top = 0; top < inner.height && first + top < count; ++top) {
    const Row shown = row_of(first + top);
    const Line end = clipped(shown.right, inner.width / 2);
    Line line = clipped(shown.left, inner.width - end.size() - (end.empty() ? 0 : 1));
    line.resize(inner.width - end.size());
    line.insert(line.end(), end.begin(), end.end());
    const bool chosen = focused && first + top == at;
    put(canvas, inner.left, inner.top + top, chosen ? lit(line, inner.width) : line);
  }
}

Area panel(Canvas& canvas, const Area& area, const State& state, Panel shown,
           std::string_view title, std::size_t count) {
  return framed(canvas, area, title, position(state.at[nth(shown)], count), state.focus == shown);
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

Row file_row(const FileRow& shown, std::size_t width) {
  const std::string indent(shown.depth * 2, ' ');
  if (shown.folder) {
    return {{{indent + "▼ " + shown.name, Look::plain}}, {}};
  }
  const Look look = shown.change == 'A'   ? Look::added
                    : shown.change == 'D' ? Look::removed
                                          : Look::warn;
  Row out{{{indent, Look::plain},
           {std::string(1, shown.change), look},
           {" " + shown.name, Look::plain}},
          {}};
  if (shown.unplaced) {
    out.right.push_back({"?", Look::bad});
  }
  for (const std::uint32_t commit :
       shown.commits | std::views::take(static_cast<std::ptrdiff_t>(width))) {
    out.right.push_back({(out.right.empty() ? "" : " ") + numbered(commit), Look::hunk});
  }
  if (shown.left_out) {
    out.right.push_back({out.right.empty() ? "left out" : " left out", Look::muted});
  }
  return out;
}

void commit_files(Canvas& canvas, const Area& area, const State& state, std::size_t commit) {
  const std::vector<std::uint32_t>& files = state.plan[commit].files;
  const auto at = static_cast<std::size_t>(std::ranges::find(files, state.open) - files.begin());
  const Area inner =
      framed(canvas, area, "[3]-Plan › " + numbered(commit), position(at, files.size()));
  listed(canvas, inner, files.size(), at, true, [&](std::size_t line) {
    const FileDiff& file = state.files[files[line]];
    return file_row({.name = file.new_path, .change = change_of(file)}, inner.width);
  });
}
}

std::string position(std::size_t at, std::size_t count) {
  return at < count ? std::to_string(at + 1) + " of " + std::to_string(count) : std::string{};
}

std::size_t first_shown(std::size_t at, std::size_t count, std::size_t height) {
  return std::min(at - std::min(at, height / 2), count - std::min(count, height));
}

void status(Canvas& canvas, const Area& area, const State& state) {
  const Area inner = framed(canvas, area, "[1]-Status", {}, state.focus == Panel::status);
  const std::string branch = state.branch.empty() ? "detached HEAD" : state.branch;
  const std::string counts = std::to_string(state.plan.size()) + " planned · " +
                             std::to_string(state.reviewed) + " reviewed";
  const std::string calm = state.warnings == 0 ? "no problems" : many(state.warnings, "warning");
  const std::string next =
      state.plan.empty() ? "nothing to apply" : "nothing written yet · apply: m";
  std::vector<Row> rows{{{{state.repo + " → " + branch, Look::plain}}, {}},
                        {{{counts + " · ", Look::plain}, {calm, Look::muted}}, {}},
                        {{{left_to_read(state), Look::plain}}, {}},
                        {{{next, Look::muted}}, {}}};
  if (state.problems > 0) {
    rows[1].left = {{many(state.problems, "problem") + " · ", Look::bad}, {counts, Look::plain}};
  }
  listed(canvas, inner, rows.size(), 1, false, [&](std::size_t line) { return rows[line]; });
}

void plan_list(Canvas& canvas, const Area& area, const State& state) {
  const std::vector<PlanRow>& rows = state.plan;
  const std::size_t at = state.at[nth(Panel::plan)];
  if (state.focus == Panel::patch && viewed(state)) {
    commit_files(canvas, area, state, at);
    return;
  }
  const Area inner = panel(canvas, area, state, Panel::plan, "[3]-Plan", rows.size());
  const std::size_t count = state.listed.size();
  const std::string head = rows.empty() ? "no commits to create"
                           : state.filter == 0
                               ? many(rows.size(), "commit") + " to create · nothing written yet"
                               : std::to_string(count) + " of " + many(rows.size(), "commit") +
                                     " · " + std::string(filters[state.filter]);
  put(canvas, inner.left, inner.top, clipped({{head, Look::muted}}, inner.width));
  const std::size_t digits = std::to_string(rows.size()).size();
  listed(canvas, {inner.left, inner.top + 1, inner.width, inner.height - 1}, count,
         count - std::min(position_of(state, at) + 1, count), state.focus == Panel::plan,
         [&](std::size_t line) {
           const std::size_t commit = state.listed[count - 1 - line];
           const PlanRow& shown = rows[commit];
           const std::string number = numbered(commit);
           const Span mark = !shown.problem.empty() ? Span{"✗", Look::bad}
                             : shown.reviewed       ? Span{"✓", Look::good}
                             : shown.facts.flag || shown.note.starts_with('!')
                                 ? Span{"!", Look::bad}
                                 : Span{" ", Look::plain};
           const Look reading = reading_looks[nth(shown.facts.reading)];
           return Row{{{std::string(digits + 1 - number.size(), ' ') + number + " ", Look::muted},
                       mark,
                       {" " + shown.title, shown.problem.empty() ? Look::plain : Look::bad}},
                      {{shown.lines == 0 && !shown.facts.size.empty() ? shown.facts.size
                                                                      : std::to_string(shown.lines),
                        reading}}};
         });
}

void file_tree(Canvas& canvas, const Area& area, const State& state) {
  const Area inner = panel(canvas, area, state, Panel::files, "[2]-Files", state.tree.size());
  if (state.tree.empty()) {
    put(canvas, inner.left, inner.top,
        clipped({{"no uncommitted changes", Look::muted}}, inner.width));
  }
  listed(canvas, inner, state.tree.size(), state.at[nth(Panel::files)], state.focus == Panel::files,
         [&](std::size_t line) { return file_row(state.tree[line], inner.width); });
}

void real_log(Canvas& canvas, const Area& area, const State& state) {
  const Area inner = panel(canvas, area, state, Panel::commits, "[4]-Commits", state.log.size());
  listed(canvas, inner, state.log.size(), state.at[nth(Panel::commits)],
         state.focus == Panel::commits, [&](std::size_t line) {
           const LogRow& shown = state.log[line];
           return Row{{{shown.id, Look::warn}, {" " + shown.subject, Look::plain}}, {}};
         });
}
}
