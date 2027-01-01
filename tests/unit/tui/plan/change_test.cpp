#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <variant>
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

KeySession whole_between() {
  ChangedFile whole = Change("b.ts").hunk(1, 1, {"-b", "+B"}).hunk(9, 9, {"-c", "+C"});
  whole.whole = true;
  return session_of({Change("a.ts").hunk(1, 1, {"-a", "+A"}).hunk(9, 9, {" top", "-z", "+Z"}),
                     whole, Change("c.ts").hunk(1, 1, {"-d", "+D"})},
                    placed({0, 0, 0, 1}));
}
}

TEST_CASE("a file kept whole is selected, moved and commented on as one") {
  KeySession session = whole_between();
  press(session, {"enter", "a"});
  CHECK(session.state.message == "single lines · a switches to whole hunks");
  press(session, {"a"});
  CHECK(session.state.message == "whole hunks · a switches to single lines");
  press(session, {"a", "n", "j", "j", "a"});
  CHECK(session.state.open == 1);
  CHECK(session.state.hunk == 1);
  CHECK(session.state.message == "this file moves as a whole");
  press(session, {"space"});
  CHECK(session.state.message == "4 lines selected · a switches to whole hunks");
  press(session, {"esc", "c", "y", "enter"});
  CHECK(session.state.message == "commented on #1 · undo: z");
  press(session, {"ctrl+p"});
  choose(session, "Move to #2");
  CHECK(laid_out(session) == Lines{"#1 a.ts:1 a.ts:9", "#2 b.ts:0 c.ts:1"});
}

TEST_CASE("lines of two hunks and a whole file move together") {
  KeySession session = whole_between();
  press(session, {"enter", "a", "space", "l", "j", "space"});
  CHECK(session.state.message == "2 lines selected · a switches to whole hunks");
  press(session, {"n", "space", "ctrl+p"});
  choose(session, "Move to #2");
  CHECK(laid_out(session) == Lines{"#1 a.ts:1/2 a.ts:9/1", "#2 a.ts:1/1 a.ts:9/2 b.ts:0 c.ts:1"});
}

TEST_CASE("a file kept whole doesn't make the lines of the next one move whole") {
  ChangedFile whole = Change("a.ts").hunk(1, 1, {"-a", "+A"});
  whole.whole = true;
  KeySession session =
      session_of({whole, Change("b.ts").hunk(1, 1, {"-b", "+B", "-c"})}, placed({0, 0}));
  press(session, {"enter", "n", "a", "space", "ctrl+p"});
  choose(session, "Move to a new commit");
  CHECK(session.history.now.plan.spots[0].size() == 1);
  CHECK(session.history.now.plan.spots[1].size() == 3);
}

TEST_CASE("a file split over three commits shows each its own lines, after a move and its undo") {
  const std::vector<ChangedFile> files{Change("a.ts")
                                           .hunk(1, 1, {"-a", "+A", "-b", "+B", "-c", "+C"})
                                           .hunk(20, 20, {"-x", "+X", " mid", "-y", "+Y"}),
                                       added("b.ts").hunk(0, 1, {"+b"}),
                                       added("c.ts").hunk(0, 1, {"+c"})};
  const std::vector<Edit> edits{
      Move{.pieces = {Piece{.slot = 0, .lines = {0, 1}}}, .to = in(0)},
      Move{.pieces = {Piece{.slot = 0, .lines = {4, 5}}, Piece{.slot = 1, .lines = {2, 3}}},
           .to = in(2)}};
  KeySession session = session_of(files, replayed(slots_of(files), placed({1, 1, 0, 2}), edits));
  const std::string one = " @@ -1,3 +1,3 @@";
  const std::string two = " @@ -20,3 +20,3 @@";
  const Lines second{" a.ts", one, " A", "-b", "+B", " c", two, "-x", "+X", " mid", " y"};
  press(session, {"j", "j"});
  CHECK(patch_of(session) == Lines{" a.ts", one, "-a", "+A", " b", " c"});
  press(session, {"k"});
  CHECK(patch_of(session) == second);
  press(session, {"enter", "a", "space", "j", "space", "ctrl+p"});
  choose(session, "Move to #3");
  CHECK(session.state.message == "Moved 2 lines to #3 · undo: z");
  CHECK(patch_of(session) ==
        Lines{" a.ts", one, " A", "-b", "+B", "-c", "+C", two, " X", " mid", "-y", "+Y"});
  press(session, {"j"});
  CHECK(patch_of(session) == Lines{" a.ts", two, "-x", "+X", " mid", " y"});
  press(session, {"z"});
  CHECK(session.history.now.plan == session.history.start);
  CHECK(patch_of(session) == second);
  press(session, {"k"});
  CHECK(patch_of(session) ==
        Lines{" a.ts", one, " A", " B", "-c", "+C", two, " X", " mid", "-y", "+Y"});
}

TEST_CASE("a filter that hides a commit leaves the file open in [2]") {
  KeySession session =
      session_of({Change("a.ts").hunk(1, 1, {"-x", "+y"}), added("b.ts").hunk(0, 1, {"+b"}),
                  Change("c.ts").hunk(1, 1, {"-x", "+y"})},
                 placed({0, 0, 1}));
  press(session, {"ctrl+s"});
  choose(session, "changes existing code");
  press(session, {"2", "d", "d"});
  CHECK(session.state.listed == std::vector<std::uint32_t>{1});
  CHECK(session.state.open == 0);
  press(session, {"ctrl+p"});
  choose(session, "Move to #1");
  CHECK(laid_out(session) == Lines{"#1 a.ts:1 b.ts:0", "#2 c.ts:1"});
  press(session, {"3"});
  CHECK(session.state.open == 2);
}

TEST_CASE("x twice on one line marks its commit and unmarks it, whatever the filter hides") {
  KeySession session = four();
  press(session, {"ctrl+s"});
  choose(session, "unreviewed");
  press(session, {"2", "enter", "x"});
  CHECK(session.state.open == 0);
  press(session, {"x"});
  CHECK(session.state.message == "#2 is not reviewed · undo: z");
  CHECK(session.history.now.plan == session.history.start);
}

TEST_CASE("x says the list is done while the filter hides commits still to read") {
  KeySession session = four();
  press(session, {"ctrl+s"});
  choose(session, "changes existing code");
  press(session, {"x", "x"});
  CHECK(session.state.message == "✓ #3 reviewed · nothing left in this list · undo: z");
  press(session, {"ctrl+s"});
  choose(session, "unreviewed");
  CHECK(session.state.listed == std::vector<std::uint32_t>{0, 3});
}

TEST_CASE("closing the patch options in [2] leaves the next command on the cursor's file") {
  const std::vector<ChangedFile> files{Change("a.ts").hunk(1, 1, {"-x", "+y"}),
                                       Change("b.ts").hunk(1, 1, {"-x", "+y"})};
  KeySession session = session_of(files, placed({0, 0}));
  press(session, {"2", "ctrl+p", "esc", "j", "d", "d"});
  CHECK(laid_out(session) == Lines{"#1 a.ts:1", "left out b.ts:1"});
  KeySession back = session_of(files, placed({0, 0}));
  press(back, {"2", "ctrl+p", "esc", "j", "ctrl+p"});
  choose(back, "Move back to Files");
  CHECK(laid_out(back) == Lines{"#1 a.ts:1", "unplaced b.ts:1"});
}

TEST_CASE("a selection over two commits goes where the menu says") {
  KeySession session = four();
  press(session, {"2", "space", "j", "j", "space", "ctrl+p"});
  choose(session, "Move to #1");
  CHECK(laid_out(session) == Lines{"#1 a.ts:1 a.ts:20 b.ts:0 c.ts:5", "#2 lib/d.ts:0"});
}

TEST_CASE("closing the patch options selects nothing") {
  KeySession session = four();
  press(session, {"enter", "ctrl+p", "esc"});
  CHECK(session.state.selected.empty());
  press(session, {"l", "ctrl+p"});
  choose(session, "Move to #1");
  CHECK(session.state.message == "Moved 1 hunk to #1 · undo: z");
}

TEST_CASE("undoing a move keeps the commit that has most lines, on a file it still has") {
  const std::vector<std::string> lines{"-a", "+A", "-b", "+B"};
  KeySession session =
      session_of({added("0.ts").hunk(0, 1, {"+0"}), Change("a.ts").hunk(1, 1, lines),
                  Change("b.ts").hunk(1, 1, lines), Change("c.ts").hunk(1, 1, {"-c"})},
                 placed({0, 0, 1, 1}));
  press(session, {"enter", "n", "a", "space", "j", "space", "j", "space", "ctrl+p"});
  choose(session, "Move to #2");
  CHECK(session.state.message.starts_with("Moved 3 lines to #2"));
  CHECK(session.state.open == 1);
  press(session, {"z"});
  CHECK(session.state.at[plan_panel] == 1);
  CHECK(session.state.open == 2);
}

TEST_CASE("single lines are for the patch: the files panel still selects a whole file") {
  KeySession session = four();
  press(session, {"enter", "a", "2", "space"});
  CHECK(session.state.message == "2 hunks selected");
  CHECK(session.state.selected.size() == 4);
}

TEST_CASE("after a move the cursor is on the hunk that moved, wherever it was before") {
  KeySession session = session_of({added("a.ts").hunk(0, 1, {"+a"}),
                                   Change("m.ts").hunk(1, 1, {"-m", "+M"}).hunk(9, 9, {"-n", "+N"}),
                                   Change("n.ts").hunk(1, 1, {"-o", "+O"})},
                                  placed({0, 0, 1, 1}));
  press(session, {"k", "enter", "space", "n"});
  CHECK(session.state.open == 2);
  press(session, {"ctrl+p"});
  choose(session, "Move to #1");
  CHECK(session.state.at[plan_panel] == 0);
  CHECK(session.state.open == 1);
  CHECK(session.state.hunk == 1);
  KeySession both = four();
  press(both, {"enter", "space", "l", "space", "ctrl+p"});
  choose(both, "Move to #3");
  CHECK(both.state.hunk == 0);
  KeySession back = four();
  press(back, {"enter", "l", "ctrl+p"});
  choose(back, "Move back");
  CHECK(back.state.hunk == 0);
  CHECK(back.state.at[patch_panel] == 3);
}

TEST_CASE("only a move into a reviewed commit says a mark cleared") {
  KeySession session = four();
  press(session, {"j", "x"});
  CHECK(session.state.plan[0].reviewed);
  press(session, {"3", "enter", "ctrl+p"});
  choose(session, "Move back");
  CHECK(session.state.message == "Moved 1 hunk to Files · undo: z");
}

TEST_CASE("x and c on a line that didn't change answer for the commit on screen") {
  const std::vector<ChangedFile> files{Change("a.ts").hunk(1, 1, {" top", "-a", "+A"}),
                                       added("b.ts").hunk(0, 1, {"+b"})};
  const std::vector<Edit> edits{Move{.pieces = {Piece{.slot = 0, .lines = {0}}}, .to = in(0)}};
  KeySession session = session_of(files, replayed(slots_of(files), placed({1, 0}), edits));
  press(session, {"j", "k", "enter", "k", "c", "y", "enter"});
  CHECK(session.state.message == "commented on #2 · undo: z");
  press(session, {"x"});
  CHECK(session.state.message.starts_with("✓ #2 reviewed"));
  press(session, {"2", "enter", "k", "x"});
  CHECK(session.state.message.starts_with("✓ #1 reviewed"));
}

TEST_CASE("e counts the lines above the cursor that the file has now") {
  KeySession session =
      session_of({Change("a.ts").hunk(5, 5, {" a", "-b", "-c", "+B", " d"})}, placed({0}));
  press(session, {"enter", "j", "j", "j", "e"});
  CHECK(session.state.at[patch_panel] == 4);
  CHECK(std::get<OpenFile>(session.action).line == 7);
}

TEST_CASE("e in the second hunk opens at that hunk's line") {
  KeySession session = four();
  press(session, {"enter", "l", "e"});
  CHECK(std::get<OpenFile>(session.action).line == 20);
}

TEST_CASE("r keeps the message's body") {
  KeySession session = four();
  REQUIRE(take_step(slots_of(session.files), session.history,
                    Step{Edit{Reword{1, "fix: a title", "and a body"}}}));
  session.state = reopened(session.state, session.files, links_of(session.files),
                           slots_of(session.files), session.history.now.plan, Style{});
  press(session, {"r", "!", "enter"});
  CHECK(session.history.now.plan.commits[1].title == "fix: a title!");
  CHECK(session.history.now.plan.commits[1].body == "and a body");
}

TEST_CASE("leaving out the only commit leaves an empty plan that still answers") {
  KeySession session = session_of({Change("a.ts").hunk(1, 1, {"-a", "+A"})}, placed({0}));
  press(session, {"d", "d"});
  CHECK(session.state.plan.empty());
  CHECK(session.state.tree[0].left_out);
  press(session, {"x"});
  CHECK(session.state.message == "this hunk is in no commit yet · place it: ctrl+p");
  press(session, {"2", "ctrl+p"});
  choose(session, "Move to a new commit on top");
  CHECK(laid_out(session) == Lines{"#1 a.ts:1"});
}

TEST_CASE("an outside edit takes the cursor along with most of its commit's lines") {
  KeySession session =
      session_of({added("a.ts").hunk(0, 1, {"+a", "+b", "+c"}), added("b.ts").hunk(0, 1, {"+d"})},
                 placed({0, 1}));
  CHECK(session.state.at[plan_panel] == 0);
  const Move most{.pieces = {Piece{.slot = 0, .lines = {1, 2}}}, .to = in(1)};
  REQUIRE(take_step(slots_of(session.files), session.history, Step{Edit{most}}));
  session.state = reopened(session.state, session.files, links_of(session.files),
                           slots_of(session.files), session.history.now.plan, Style{});
  CHECK(session.state.at[plan_panel] == 1);
}
}
