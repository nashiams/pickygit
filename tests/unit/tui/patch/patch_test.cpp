#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"
#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Lines = std::vector<std::string>;

KeySession split(const Lines& lines, const std::vector<Edit>& edits) {
  const std::vector<ChangedFile> files{Change("a.ts").hunk(1, 1, lines),
                                       added("b.ts").hunk(0, 1, {"+b"}),
                                       added("c.ts").hunk(0, 1, {"+c"})};
  return session_of(files, replayed(slots_of(files), placed({1, 0, 2}), edits));
}

Edit move(const std::vector<std::uint32_t>& lines, const Spot& to) {
  return Move{.pieces = {Piece{.slot = 0, .lines = lines}}, .to = to};
}

Lines body(const KeySession& session) {
  Lines rows = patch_of(session);
  rows.erase(rows.begin(), rows.begin() + 2);
  return rows;
}

std::size_t cursor_row(const KeySession& session) {
  const std::vector<std::string> rows = rows_of(looks(session.state, {80, 24}));
  return static_cast<std::size_t>(
      std::ranges::find_if(rows, [](const std::string& row) { return row.contains("cccc"); }) -
      rows.begin());
}
}

TEST_CASE("a commit shows its own lines over what the commits below it left") {
  KeySession session =
      split({"-a", "+A", "-b", "+B", "-c", "+C"}, {move({0, 1}, in(0)), move({4, 5}, in(2))});
  press(session, {"j", "j"});
  CHECK(body(session) == Lines{"-a", "+A", " b", " c"});
  press(session, {"k"});
  CHECK(body(session) == Lines{" A", "-b", "+B", " c"});
  press(session, {"k"});
  CHECK(body(session) == Lines{" A", " B", "-c", "+C"});
}

TEST_CASE("lines in no commit read as not changed yet") {
  KeySession session =
      split({"-a", "+A", "-b", "+B", "-c", "+C"}, {move({0, 1}, unplaced), move({4, 5}, left_out)});
  CHECK(body(session) == Lines{" a", "-b", "+B", " c"});
  press(session, {"2"});
  CHECK(patch_of(session)[1] == " @@ -1,3 +1,3 @@ #2 ? left out");
  CHECK(body(session) == Lines{"-a", "+A", "-b", "+B", "-c", "+C"});
}

TEST_CASE("a file in two commits shows each one its own hunk") {
  KeySession session = session_of(
      {Change("a.ts").hunk(1, 1, {"-one", "+ONE"}).hunk(9, 9, {"-two", "+TWO"})}, placed({0, 1}));
  CHECK(patch_of(session) == Lines{" a.ts", " @@ -1,1 +1,1 @@", "-one", "+ONE"});
  press(session, {"k"});
  CHECK(patch_of(session) == Lines{" a.ts", " @@ -9,1 +9,1 @@", "-two", "+TWO"});
}

TEST_CASE("three lines of context stay around each change") {
  KeySession session = split({" 1", " 2", " 3", " 4", "-x", " 5", " 6", " 7", " 8", " 9", " 10",
                              " 11", "+y", " 12", " 13", " 14", " 15"},
                             {});
  CHECK(body(session) == Lines{" 2", " 3", " 4", "-x", " 5", " 6", " 7", " 9", " 10", " 11", "+y",
                               " 12", " 13", " 14"});
  press(session, {"enter", "{"});
  CHECK(session.state.message == "2 lines of context");
  CHECK(body(session) == Lines{" 3", " 4", "-x", " 5", " 6", " 10", " 11", "+y", " 12", " 13"});
}

TEST_CASE("lines that only a later commit adds don't use up the context") {
  const KeySession session =
      split({"-x", "+later", "+last", " 1", " 2", " 3", " 4"}, {move({1, 2}, in(2))});
  CHECK(body(session) == Lines{"-x", " 1", " 2", " 3"});
}

TEST_CASE("side by side, only the side of the selected line is marked") {
  KeySession session = four();
  press(session, {"enter", "a", "space", "+", "+"});
  const std::vector<std::string> rows = rows_of(render(session.state, {124, 36}));
  const auto row =
      std::ranges::find_if(rows, [](const std::string& each) { return each.contains("-two"); });
  REQUIRE(row != rows.end());
  CHECK(row->starts_with("▌-two"));
  CHECK(row->contains("│+TWO"));
  const std::string marks =
      rows_of(looks(session.state, {124, 36}))[static_cast<std::size_t>(row - rows.begin())];
  CHECK(marks.substr(1, 60) == std::string(60, 'c'));
  CHECK(!marks.substr(61).contains('c'));
}

TEST_CASE("the cursor's line stays two thirds down a long patch") {
  Lines lines(100, "+line");
  KeySession session = session_of({added("a.ts").hunk(0, 1, lines)}, placed({0}));
  press(session, {"2", "enter"});
  CHECK(cursor_row(session) == 3);
  press(session, Lines(11, "j"));
  CHECK(cursor_row(session) == 14);
  press(session, Lines(40, "j"));
  CHECK(cursor_row(session) == 14);
  press(session, Lines(60, "j"));
  CHECK(cursor_row(session) == 14);
}

TEST_CASE("a missing newline mark is never compared word by word") {
  const std::string mark = "\\ No newline at end of file";
  const State state{
      {made_up("a.txt", {"-keep this", "-No newline", "+keep that", mark})}, 0, View::full};
  const std::vector<std::string> rows = rows_of(looks(state, {80, 16}));
  CHECK(rows[3].contains("rrrrrrRRRR"));
  CHECK(rows[4] == "m" + std::string(11, 'r') + std::string(67, ' ') + "m");
  CHECK(rows[5].contains("aaaaaaAAAA"));
  CHECK(rows[6] == "m" + std::string(mark.size(), 'm') + std::string(78 - mark.size(), ' ') + "m");
}

TEST_CASE("a long line under the cursor shows all of its rows") {
  const std::string line = "+" + times("a", 60) + times("b", 60);
  KeySession session = session_of({Change("a.ts").hunk(1, 1, {line})}, placed({0}));
  press(session, {"enter"});
  CHECK(std::ranges::any_of(rows_of(render(session.state, {80, 24})),
                            [](const std::string& row) { return row.contains(times("b", 20)); }));
}
}
