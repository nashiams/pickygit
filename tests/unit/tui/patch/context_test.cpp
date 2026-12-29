#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/pieces.hpp"
#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Lines = std::vector<std::string>;

KeySession reading(const std::vector<Hunk>& hunks) {
  ChangedFile file = Change("a.txt");
  file.diff.hunks = hunks;
  KeySession session = session_of({file}, placed(std::vector<std::uint32_t>(hunks.size())));
  session.text = "one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\n";
  press(session, {"2", "enter", "}"});
  return session;
}

Lines body(const KeySession& session) {
  Lines rows = patch_of(session);
  std::erase_if(rows, [](const std::string& row) { return row.starts_with(" @@"); });
  rows.erase(rows.begin());
  return rows;
}
}

TEST_CASE("more context goes on from where each hunk starts and ends") {
  KeySession session = reading({hunk(2, 1, 2, 1, {"-2", "+two"}), hunk(5, 1, 4, 0, {"-gone"})});
  CHECK(body(session) == Lines{" one", "-2", "+two", " three", " four", "-gone", " five"});
  press(session, {"}"});
  CHECK(body(session) == Lines{" one", "-2", "+two", " three", " four", "-gone", " five", " six"});
  press(session, Lines(9, "}"));
  CHECK(body(session) == Lines{" one", "-2", "+two", " three", " four", "-gone", " five", " six",
                               " seven", " eight"});
}

TEST_CASE("wide context shows each line between three changes once") {
  KeySession session = reading({hunk(1, 1, 1, 1, {"-1", "+one"}), hunk(4, 1, 4, 1, {"-4", "+four"}),
                                hunk(7, 1, 7, 1, {"-7", "+seven"})});
  press(session, Lines(9, "}"));
  CHECK(body(session) == Lines{"-1", "+one", " two", " three", "-4", "+four", " five", " six", "-7",
                               "+seven", " eight"});
}

TEST_CASE("added context is plain text, and never looks selected") {
  KeySession session = reading({hunk(2, 1, 2, 1, {"-2", "+two"})});
  press(session, {"space", "+", "+"});
  const Lines text = rows_of(render(session.state, {80, 24}));
  CHECK(text[3] == boxed(" one", "", 78));
  CHECK(text[4].starts_with("▌-2"));
  CHECK(text[5].starts_with("▌+two"));
  CHECK(text[6] == boxed(" three", "", 78));
  const Lines marks = rows_of(looks(session.state, {80, 24}));
  CHECK(marks[3] == "g" + std::string(78, ' ') + "g");
}

TEST_CASE("only asking for more lines than git gave reads the file") {
  KeySession session = four();
  press(session, {"enter", "{"});
  CHECK(std::holds_alternative<std::monostate>(session.action));
  press(session, {"{", "}"});
  CHECK(session.state.message == "2 lines of context");
  CHECK(std::holds_alternative<std::monostate>(session.action));
}

TEST_CASE("ctrl+w compares each pair of lines, and the cursor leaves a hidden one") {
  KeySession session =
      session_of({Change("a.ts")
                      .hunk(1, 1, {" top", "-b", "-  a", "-xa", "+c", "+\ta", "+ya", " end"})
                      .hunk(20, 20, {"-far", "-one  two", "+FAR", "+one two"})},
                 placed({0, 0}));
  press(session, {"enter", "j", "ctrl+w"});
  CHECK(body(session) ==
        Lines{" top", "-b", "-xa", "+c", "     a", "+ya", " end", "-far", "+FAR", " one two"});
  CHECK(session.state.at[patch_panel] == 1);
}

TEST_CASE("a missing newline mark after a line that didn't change keeps its own look") {
  const std::string mark = "\\ No newline at end of file";
  const State state{{made_up("a.txt", {"-a", "+b", " c", mark})}, 0, View::full};
  CHECK(rows_of(render(state, {80, 16}))[6] == boxed(mark, "", 78));
  CHECK(rows_of(looks(state, {80, 16}))[6] ==
        "m" + std::string(mark.size(), 'm') + std::string(78 - mark.size(), ' ') + "m");
}

TEST_CASE("a missing newline mark is not compared with the line it stands beside") {
  const std::string mark = "\\ No newline at end of file";
  const std::string last = "-last at end of file";
  const State state{{made_up("a.txt", {"-a", last, "+b", mark})}, 0, View::full};
  const Lines marks = rows_of(looks(state, {80, 16}));
  CHECK(marks[4] == "m" + std::string(last.size(), 'r') + std::string(78 - last.size(), ' ') + "m");
  CHECK(marks[6] == "m" + std::string(mark.size(), 'm') + std::string(78 - mark.size(), ' ') + "m");
}

TEST_CASE("each side wraps to its own width") {
  const std::string name(60, 'n');
  const State state{
      {made_up(name, {"-" + std::string(60, 'x'), "+" + std::string(60, 'y')})}, 0, View::full};
  const Lines rows = rows_of(render(state, {125, 16}));
  const auto pair = [](const std::string& one, const std::string& two) {
    return boxed(one, "", 60) + boxed(two, "", 61);
  };
  CHECK(rows[1] == pair(" " + std::string(59, 'n'), " " + name));
  CHECK(rows[2] == pair(" n", ""));
  CHECK(rows[4] == pair("-" + std::string(59, 'x'), "+" + std::string(60, 'y')));
  CHECK(rows[5] == pair(" x", ""));
}

TEST_CASE("an added line alone is marked on its own side") {
  KeySession session = four();
  press(session, {"j", "enter", "space", "+", "+"});
  const Lines rows = rows_of(render(session.state, {124, 36}));
  const auto row =
      std::ranges::find_if(rows, [](const std::string& each) { return each.contains("+b1"); });
  REQUIRE(row != rows.end());
  CHECK(row->starts_with("│ "));
  CHECK(row->contains("▌+b1"));
}
}
