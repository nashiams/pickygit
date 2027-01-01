#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/note/facts.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
#include "edits.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
std::vector<std::string> left_looks(const State& state) {
  std::vector<std::string> out{};
  for (const std::string& row : rows_of(looks(state, {160, 45}))) {
    out.push_back(row.substr(0, 64));
  }
  return out;
}

std::string marked(std::string_view left, std::string_view right) {
  return "m" + std::string(left) + std::string(62 - left.size() - right.size(), ' ') +
         std::string(right) + "m";
}

std::string chosen_row(const State& state) {
  std::string out{};
  const std::vector<std::string> marks = left_looks(state);
  for (std::size_t row = 0; const std::string& text : left_side(state)) {
    out += marks[row].find(std::string(62, 'c')) == 1 ? text : "";
    ++row;
  }
  return out;
}

State twelve() {
  State state{};
  for (std::uint32_t at = 0; at < 12; ++at) {
    const std::string number = std::to_string(at + 1);
    state.plan.push_back({.title = "feat(router): add route " + number, .lines = 100});
    state.listed.push_back(at);
    state.tree.push_back({.name = "route" + number + ".ts", .change = 'M', .commits = {at}});
    state.log.push_back({.id = "602ee77", .subject = "fix(router): route " + number});
  }
  state.at = {0, 3, 1, 2, 9};
  return state;
}
}

TEST_CASE("the smallest window still shows every panel") {
  State state{};
  state.repo = "hono";
  state.branch = "main";
  state.message = "✓ #1 reviewed · undo: z";
  state.plan = {PlanRow{.title = "docs: explain the router", .lines = 3, .reviewed = true},
                PlanRow{.title = "fix(router): keep the slash",
                        .lines = 12,
                        .facts = {.lines = {"changes 4 existing lines"}}}};
  state.listed = {0, 1};
  state.reviewed = 1;
  state.changing = 1;
  state.log = {LogRow{.id = "602ee776", .subject = "chore: bump"}};
  state.at = {0, 0, 1, 0, 0};
  CHECK(rows_of(render(state, {60, 16})) ==
        std::vector<std::string>{"╭─[1]-Status───────────╮╭─Note #2──────────────────────────╮",
                                 "│2 planned · 1 reviewe…││  title     fix(router): keep the…│",
                                 "╰──────────────────────╯│  pickygit  changes 4 existing li…│",
                                 "╭─[2]-Files────────────╮│  you       not reviewed yet · x …│",
                                 "│no uncommitted changes│╰──────────────────────────────────╯",
                                 "╰──────────────────────╯╭─Patch────────────────────────────╮",
                                 "╭─[3]-Plan─────────────╮│                                  │",
                                 "│2 commits to create ·…││                                  │",
                                 "│#2   fix(router): … 12││                                  │",
                                 "│#1 ✓ docs: explain … 3││                                  │",
                                 "╰───────────────2 of 2─╯│                                  │",
                                 "╭─[4]-Commits──────────╮│                                  │",
                                 "│602ee776 chore: bump  ││                                  │",
                                 "╰───────────────1 of 1─╯╰──────────────────────────────────╯",
                                 "✓ #1 reviewed · undo: z",
                                 "Looks right: x | Hunk in the wrong place: enter | Comment: …"});
  const auto status = [&state](std::size_t height, std::size_t row) {
    return left_side(state, {60, height})[row];
  };
  CHECK(status(22, 1) == boxed("2 planned · 1 reviewe…", "", 22));
  CHECK(status(23, 1) == boxed("hono → main", "", 22));
  CHECK(status(23, 2) == boxed("2 planned · 1 reviewe…", "", 22));
  CHECK(status(23, 4) == boxed("nothing written yet ·…", "", 22));
  state.problems = 2;
  CHECK(status(16, 1) == boxed("2 problems · 2 planne…", "", 22));
  CHECK(status(23, 2) == boxed("2 problems · 2 planne…", "", 22));
}

TEST_CASE("each panel keeps its own cursor and shows it when it has the focus") {
  State state = twelve();
  state.focus = Panel::files;
  CHECK(chosen_row(state) == boxed("M route4.ts", "#4"));
  state.focus = Panel::plan;
  CHECK(chosen_row(state) == boxed(" #2   feat(router): add route 2", "100"));
  CHECK(left_side(state)[18] == boxed("#12   feat(router): add route 12", "100"));
  state.focus = Panel::commits;
  CHECK(chosen_row(state) == boxed("602ee77 fix(router): route 3"));
  state.focus = Panel::patch;
  CHECK(chosen_row(state).empty());
}

TEST_CASE("the line count's colour says how closely to read a commit") {
  State state{};
  state.focus = Panel::files;
  state.plan = {PlanRow{.title = "docs: explain the router", .lines = 3},
                PlanRow{.title = "feat(router): add groups",
                        .lines = 120,
                        .facts = {.reading = ReadingLevel::read}},
                PlanRow{.title = "refactor(router): share the trie",
                        .lines = 48,
                        .facts = {.flag = true, .reading = ReadingLevel::closely}}};
  state.listed = {0, 1, 2};
  const std::vector<std::string> text = left_side(state);
  CHECK(text[18] == boxed("#3 ! refactor(router): share the trie", "48"));
  CHECK(text[19] == boxed("#2   feat(router): add groups", "120"));
  CHECK(text[20] == boxed("#1   docs: explain the router", "3"));
  const std::vector<std::string> marks = left_looks(state);
  CHECK(marks[18] == marked("mmmb", "ww"));
  CHECK(marks[19] == marked("mmm", ""));
  CHECK(marks[20] == marked("mmm", "m"));
  state.plan[2].reviewed = true;
  CHECK(left_side(state)[18] == boxed("#3 ✓ refactor(router): share the trie", "48"));
  state.plan[2].problem = "needs #2 first · move it up: ctrl+k";
  CHECK(left_side(state)[18] == boxed("#3 ✗ refactor(router): share the trie", "48"));
}

TEST_CASE("a commit of binary files alone shows their size instead of a line count") {
  const std::vector<ChangedFile> files{asset("logo.png").bytes(2'097'152),
                                       asset("icon.png").bytes(2'097'152),
                                       Change("a.ts").hunk(1, 1, {"-a", "+b"})};
  const std::vector<std::string> text =
      left_side(opened(files, links_of(files), placed({0, 1, 1}), Style{}));
  CHECK(text[18].ends_with(" 2│"));
  CHECK(text[19].ends_with(" 2.0 MB│"));
}

TEST_CASE("the files panel says what happened to each file and where its hunks went") {
  const std::vector<ChangedFile> files{
      Change("src/cache.ts").old_mode("").hunk(0, 1, {"+a"}),
      Change("src/cookie.ts").new_mode("").hunk(1, 0, {"-b"}),
      Change("src/index.ts")
          .hunk(1, 1, {"+c"})
          .hunk(20, 21, {"+d"})
          .hunk(40, 42, {"+e"})
          .hunk(60, 63, {"+f"}),
      Change("src/router.ts").from("src/old.ts").hunk(1, 1, {"-g", "+h"}),
      Change("src/types.ts").hunk(1, 1, {"+i"}),
      Change("src/url.ts").hunk(1, 1, {"+j"})};
  const std::vector<Edit> edits{
      Move{.pieces = named(files, {"src/index.ts:40", "src/types.ts:1"}), .to = unplaced},
      Move{.pieces = named(files, {"src/index.ts:60", "src/url.ts:1"}), .to = left_out}};
  const State state =
      opened(files, links_of(files),
             replayed(slots_of(files), placed({0, 1, 0, 2, 2, 2, 1, 1, 1}), edits), Style{});
  const std::vector<std::string> text = left_side(state);
  CHECK(text[7] == boxed("▼ src"));
  CHECK(text[8] == boxed("  M index.ts", "? #1 #3 left out"));
  CHECK(text[9] == boxed("  M types.ts", "?"));
  CHECK(text[10] == boxed("  A cache.ts", "#1"));
  CHECK(text[11] == boxed("  D cookie.ts", "#2"));
  CHECK(text[12] == boxed("  R router.ts", "#2"));
  CHECK(text[13] == boxed("  M url.ts", "left out"));
  const std::vector<std::string> marks = left_looks(state);
  CHECK(marks[8] == marked("  w", "bhhhhhhmmmmmmmmm"));
  CHECK(marks[9] == marked("  w", "b"));
  CHECK(marks[10] == marked("  a", "hh"));
  CHECK(marks[11] == marked("  r", "hh"));
  CHECK(marks[12] == marked("  w", "hh"));
  CHECK(marks[13] == marked("  w", "mmmmmmmm"));
}

TEST_CASE("a file in many commits lists them over half the row at most") {
  State state{};
  state.tree = {FileRow{
      .name = "index.ts", .change = 'M', .commits = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}};
  CHECK(left_side(state, {80, 24})[7] == boxed("M index.ts", "#1 #2 #3 #4 #5…", 30));
}
}
