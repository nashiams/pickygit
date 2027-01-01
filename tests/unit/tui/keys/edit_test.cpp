#include <doctest/doctest.h>

#include <string>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
#include "tui/keys/session.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Lines = std::vector<std::string>;

Lines untouched() { return {"#1 b.ts:0", "#2 a.ts:1 a.ts:20", "#3 c.ts:5", "#4 lib/d.ts:0"}; }

std::vector<bool> reviewed(const KeySession& session) {
  std::vector<bool> out{};
  for (const PlanRow& row : session.state.plan) {
    out.push_back(row.reviewed);
  }
  return out;
}
}

TEST_CASE("x marks a commit and goes to the next that changes existing code, then to the rest") {
  KeySession session = four();
  press(session, {"x"});
  CHECK(session.state.message == "✓ #2 reviewed · next that changes existing code: #3 · undo: z");
  CHECK(session.state.at[plan_panel] == 2);
  CHECK(session.state.open == 2);
  CHECK(session.state.reviewed == 1);
  press(session, {"x"});
  CHECK(session.state.message == "✓ #3 reviewed · next to read: #4 · undo: z");
  press(session, {"x"});
  CHECK(session.state.message == "✓ #4 reviewed · next to read: #1 · undo: z");
  press(session, {"x"});
  CHECK(session.state.message == "✓ #1 reviewed · nothing left in this list · undo: z");
  CHECK(session.state.at[plan_panel] == 0);
  CHECK(reviewed(session) == std::vector<bool>{true, true, true, true});
  press(session, {"x"});
  CHECK(session.state.message == "#1 is not reviewed · undo: z");
  CHECK(session.state.at[plan_panel] == 0);
  CHECK(reviewed(session) == std::vector<bool>{false, true, true, true});
}

TEST_CASE("x inside a commit goes to the next commit's patch") {
  KeySession session = four();
  press(session, {"enter", "x"});
  CHECK(session.state.focus == Panel::patch);
  CHECK(session.state.at[plan_panel] == 2);
  CHECK(session.state.open == 2);
}

TEST_CASE("x on a hunk in the files panel's patch marks its commit and stays there") {
  KeySession session = four();
  press(session, {"2", "j", "j", "enter", "x"});
  CHECK(reviewed(session) == std::vector<bool>{false, false, true, false});
  CHECK(session.state.open == 2);
}

TEST_CASE("z and Z walk the edits both ways and say when there are none") {
  KeySession session = four();
  press(session, {"z"});
  CHECK(session.state.message == "nothing to undo");
  press(session, {"x", "z"});
  CHECK(session.state.message == "undone · redo: Z");
  CHECK(reviewed(session) == std::vector<bool>{false, false, false, false});
  press(session, {"Z"});
  CHECK(session.state.message == "redone · undo: z");
  CHECK(reviewed(session) == std::vector<bool>{false, true, false, false});
  press(session, {"Z"});
  CHECK(session.state.message == "nothing to redo");
}

TEST_CASE("a selected hunk moves to the commit chosen by name, and the cursor follows it") {
  KeySession session = four();
  press(session, {"enter", "l", "space"});
  CHECK(session.state.message == "1 hunk selected · a switches to single lines");
  CHECK(patch_of(session) == Lines{" a.ts", " @@ -1,3 +1,3 @@", " one", "-two", "+TWO", " three",
                                   " @@ -20,1 +20,1 @@", "▌-far", "▌+FAR"});
  press(session, {"ctrl+p"});
  const Menu menu = std::get<Menu>(session.state.popup);
  Lines labels{};
  for (const Choice& choice : menu.choices) {
    labels.push_back(choice.label);
  }
  CHECK(labels == Lines{"Move to a new commit below #2", "Move back to Files (unassigned)",
                        "Leave out (stays uncommitted)",
                        "Move to #1 " + session.state.plan[0].title,
                        "Move to #3 " + session.state.plan[2].title,
                        "Move to #4 " + session.state.plan[3].title});
  choose(session, "Move to #3");
  CHECK(session.state.message == "Moved 1 hunk to #3 · undo: z");
  CHECK(laid_out(session) == Lines{"#1 b.ts:0", "#2 a.ts:1", "#3 a.ts:20 c.ts:5", "#4 lib/d.ts:0"});
  CHECK(session.state.focus == Panel::plan);
  CHECK(session.state.at[plan_panel] == 2);
  CHECK(session.state.open == 0);
  CHECK(session.state.hunk == 1);
  CHECK(session.state.selected.empty());
  press(session, {"z"});
  CHECK(laid_out(session) == untouched());
}

TEST_CASE("the commits a hunk's commit needs are offered first, the nearest one on top") {
  KeySession session = linked_session(
      {added("a.ts").hunk(0, 1, {"+a"}), added("b.ts").hunk(0, 1, {"+b"}),
       added("c.ts").hunk(0, 1, {"+c"}),
       Change("d.ts").uses({"a.ts", "b.ts"}).hunk(1, 1, {"-d", "+D"}).hunk(9, 9, {"-e", "+E"})},
      placed({0, 1, 2, 3, 3}));
  press(session, {"enter", "ctrl+p"});
  Lines labels{};
  for (const Choice& choice : std::get<Menu>(session.state.popup).choices) {
    labels.push_back(choice.label.substr(0, 10));
  }
  CHECK(labels ==
        Lines{"Move to #2", "Move to #1", "Move to a ", "Move back ", "Leave out ", "Move to #3"});
}

TEST_CASE("moving into a reviewed commit says its mark cleared") {
  KeySession session = four();
  press(session, {"k", "x", "3"});
  CHECK(session.state.at[plan_panel] == 1);
  press(session, {"enter", "ctrl+p"});
  choose(session, "Move to #3");
  CHECK(session.state.message == "Moved 1 hunk to #3 · its ✓ cleared because it changed · undo: z");
  CHECK(reviewed(session) == std::vector<bool>{false, false, false, false});
}

TEST_CASE("a move to a new commit clears no mark beside it and doesn't say it did") {
  KeySession below = four();
  press(below, {"x", "x", "j", "j"});
  CHECK(below.state.plan[1].reviewed);
  press(below, {"enter", "ctrl+p"});
  choose(below, "Move to a new commit below #2");
  CHECK(below.state.message == "Moved 1 hunk to a new commit, #2 · undo: z");
  CHECK(laid_out(below)[3] == "#4 c.ts:5");
  CHECK(below.state.plan[3].reviewed);
  KeySession top = four();
  press(top, {"k", "k", "x"});
  CHECK(top.state.plan[3].reviewed);
  press(top, {"enter", "ctrl+p"});
  choose(top, "Move back");
  press(top, {"2", "enter", "ctrl+p"});
  choose(top, "Move to a new commit on top");
  CHECK(top.state.message == "Moved 1 hunk to a new commit, #5 · undo: z");
  CHECK(top.state.plan[3].reviewed);
}

TEST_CASE("a hunk goes to a new commit, back to the files panel, or out") {
  KeySession fresh = four();
  press(fresh, {"enter", "ctrl+p"});
  choose(fresh, "Move to a new commit");
  CHECK(fresh.state.message == "Moved 1 hunk to a new commit, #2 · undo: z");
  CHECK(laid_out(fresh) ==
        Lines{"#1 b.ts:0", "#2 a.ts:1", "#3 a.ts:20", "#4 c.ts:5", "#5 lib/d.ts:0"});
  CHECK(fresh.state.at[plan_panel] == 1);
  KeySession back = four();
  press(back, {"enter", "ctrl+p"});
  choose(back, "Move back");
  CHECK(back.state.message == "Moved 1 hunk to Files · undo: z");
  CHECK(back.state.focus == Panel::patch);
  CHECK(back.state.at[plan_panel] == 1);
  CHECK(back.state.hunk == 1);
  CHECK(back.state.tree[0].unplaced);
  press(back, {"2", "enter", "x"});
  CHECK(back.state.message == "this hunk is in no commit yet · place it: ctrl+p");
  press(back, {"ctrl+p"});
  choose(back, "Move to a new commit on top");
  CHECK(back.state.message == "Moved 1 hunk to a new commit, #5 · undo: z");
  CHECK(back.state.focus == Panel::patch);
  KeySession out = four();
  press(out, {"enter", "ctrl+p"});
  choose(out, "Leave out");
  CHECK(out.state.message == "Left out 1 hunk · it stays on disk · undo: z");
  CHECK(out.state.tree[0].left_out);
}

TEST_CASE("d says it never deletes, and leaves out only on a second press in a row") {
  KeySession session = four();
  press(session, {"enter", "d"});
  CHECK(
      session.state.message ==
      "pickygit never deletes code. d leaves this out; it stays on disk. Press d again to do it.");
  CHECK(laid_out(session) == untouched());
  press(session, {"l", "d"});
  CHECK(laid_out(session) == untouched());
  press(session, {"d"});
  CHECK(session.state.message == "Left out 1 hunk · it stays on disk · undo: z");
  CHECK(laid_out(session) ==
        Lines{"#1 b.ts:0", "#2 a.ts:1", "#3 c.ts:5", "#4 lib/d.ts:0", "left out a.ts:20"});
  press(session, {"z", "3", "d", "d"});
  CHECK(session.state.message == "Left out 2 hunks · it stays on disk · undo: z");
  CHECK(laid_out(session) ==
        Lines{"#1 b.ts:0", "#2 c.ts:5", "#3 lib/d.ts:0", "left out a.ts:1 a.ts:20"});
  CHECK(session.state.at[plan_panel] < 3);
}

TEST_CASE("single lines split a hunk, and each commit shows its own part of it") {
  KeySession session = four();
  press(session, {"enter", "a", "space"});
  CHECK(session.state.message == "1 line selected · a switches to whole hunks");
  CHECK(patch_of(session)[3] == "▌-two");
  CHECK(patch_of(session)[4] == "+TWO");
  press(session, {"j", "j", "space"});
  CHECK(session.state.message == "nothing to select here");
  press(session, {"ctrl+p"});
  choose(session, "Move to #1");
  CHECK(session.state.message == "Moved 1 line to #1 · undo: z");
  CHECK(laid_out(session) ==
        Lines{"#1 a.ts:1/1 b.ts:0", "#2 a.ts:1/2 a.ts:20", "#3 c.ts:5", "#4 lib/d.ts:0"});
  CHECK(patch_of(session) == Lines{" a.ts", " @@ -1,3 +1,3 @@", " one", "-two", " three"});
  press(session, {"k"});
  CHECK(patch_of(session) == Lines{" a.ts", " @@ -1,3 +1,3 @@", " one", "+TWO", " three",
                                   " @@ -20,1 +20,1 @@", "-far", "+FAR"});
}

TEST_CASE("space toggles, adds up over files, and esc drops the selection first") {
  KeySession session = four();
  press(session, {"2", "space"});
  CHECK(session.state.message == "2 hunks selected");
  press(session, {"j", "space"});
  CHECK(session.state.message == "3 hunks selected");
  press(session, {"k", "space"});
  CHECK(session.state.message == "1 hunk selected");
  press(session, {"j", "space"});
  CHECK(session.state.message == "nothing selected");
  press(session, {"j", "j", "space"});
  CHECK(session.state.message == "nothing to select here");
  press(session, {"ctrl+p"});
  CHECK(session.state.message == "nothing to select here");
  press(session, {"3", "enter", "space", "esc"});
  CHECK(session.state.selected.empty());
  CHECK(session.state.focus == Panel::patch);
}

TEST_CASE("a file without hunks moves as a whole") {
  KeySession session = session_of(
      {asset("a.png").bytes(9), Change("b.ts").hunk(1, 1, {"-b", "+B"})}, placed({0, 1}));
  press(session, {"2", "enter", "a"});
  CHECK(session.state.message == "this file moves as a whole");
  press(session, {"ctrl+p"});
  choose(session, "Move to #2");
  CHECK(laid_out(session) == Lines{"#1 a.png:0 b.ts:1"});
}

TEST_CASE("s and f squash into the commit below, keeping one title or the other") {
  KeySession session = four();
  press(session, {"r", "!", "enter", "k", "r", "?", "enter", "s"});
  CHECK(session.state.message == "#3 squashed into #2 · undo: z");
  CHECK(laid_out(session) == Lines{"#1 b.ts:0", "#2 a.ts:1 a.ts:20 c.ts:5", "#3 lib/d.ts:0"});
  CHECK(session.state.at[plan_panel] == 1);
  CHECK(session.state.plan[1].title.ends_with("!"));
  CHECK(session.history.now.plan.commits[1].body.ends_with("?"));
  press(session, {"z", "3", "k", "f"});
  CHECK(session.history.now.plan.commits.size() == 3);
  CHECK(session.history.now.plan.commits[1].body.empty());
  KeySession marked = four();
  press(marked, {"x", "s"});
  CHECK(marked.state.message == "#3 squashed into #2 · its ✓ cleared because it changed · undo: z");
  KeySession lowest = four();
  press(lowest, {"j", "s"});
  CHECK(lowest.state.message == "#1 has nothing below it");
  CHECK(laid_out(lowest) == untouched());
}

TEST_CASE("ctrl+j and ctrl+k move a commit and the cursor goes with it") {
  KeySession session = four();
  press(session, {"ctrl+k"});
  CHECK(session.state.message == "#2 moved up to #3 · undo: z");
  CHECK(session.state.at[plan_panel] == 2);
  CHECK(session.state.open == 0);
  CHECK(laid_out(session) == Lines{"#1 b.ts:0", "#2 c.ts:5", "#3 a.ts:1 a.ts:20", "#4 lib/d.ts:0"});
  press(session, {"ctrl+k", "ctrl+k"});
  CHECK(session.state.message == "#4 has nothing above it");
  press(session, {"ctrl+j", "ctrl+j"});
  CHECK(session.state.message == "#3 moved down to #2 · undo: z");
  CHECK(laid_out(session) == untouched());
  press(session, {"ctrl+j", "ctrl+j"});
  CHECK(session.state.message == "#1 has nothing below it");
}

TEST_CASE("r edits the title in place, and an empty one goes back to the draft") {
  KeySession session = four();
  const std::string draft = session.state.plan[1].title;
  press(session, {"r"});
  CHECK(std::get<Prompt>(session.state.popup).title == "Reword #2");
  CHECK(std::get<Prompt>(session.state.popup).text == draft);
  press(session, {"space", "é", "x", "backspace", "backspace", "e", "enter"});
  CHECK(session.state.message == "#2 reworded · undo: z");
  CHECK(session.state.plan[1].title == draft + " e");
  CHECK(!session.state.plan[1].draft);
  press(session, {"r", "enter"});
  CHECK(session.state.message == "nothing changed");
  CHECK(std::holds_alternative<std::monostate>(session.action));
  press(session, {"r"});
  press(session, Lines(draft.size() + 5, "backspace"));
  CHECK(std::get<Prompt>(session.state.popup).text.empty());
  press(session, {"enter"});
  CHECK(session.state.plan[1].title == draft);
  CHECK(session.state.plan[1].draft);
  press(session, {"r", "z", "tab", "ctrl+w", "esc"});
  CHECK(session.state.plan[1].draft);
  CHECK(std::holds_alternative<std::monostate>(session.state.popup));
}

TEST_CASE("R asks for the message in the editor") {
  KeySession session = four();
  press(session, {"R"});
  REQUIRE(std::holds_alternative<EditMessage>(session.action));
  CHECK(std::get<EditMessage>(session.action).commit == 1);
  CHECK(session.state.message == "#2 reworded · undo: z");
}

TEST_CASE("c comments on the commit, or on the line under the cursor") {
  KeySession session = four();
  press(session, {"c"});
  type(session, "too big");
  press(session, {"enter"});
  CHECK(session.state.message == "commented on #2 · undo: z");
  CHECK(session.state.plan[1].comments == Lines{"too big"});
  press(session, {"enter", "j", "c", "y", "enter"});
  CHECK(session.state.message == "commented on a line of #2 · undo: z");
  const std::vector<Comment> comments = session.history.now.plan.commits[1].comments;
  REQUIRE(comments.size() == 2);
  CHECK(!comments[0].on);
  CHECK(comments[1].on == Piece{.slot = 0, .lines = {1}});
  CHECK(session.state.plan[1].comments == Lines{"too big", "y"});
  press(session, {"c", "enter"});
  CHECK(session.history.now.plan.commits[1].comments.size() == 2);
}

TEST_CASE("e opens the file at the line under the cursor") {
  KeySession session = four();
  press(session, {"enter", "e"});
  REQUIRE(std::holds_alternative<OpenFile>(session.action));
  CHECK(std::get<OpenFile>(session.action).path == "a.ts");
  CHECK(std::get<OpenFile>(session.action).line == 2);
  press(session, {"j", "j", "e"});
  CHECK(std::get<OpenFile>(session.action).line == 3);
  KeySession gone =
      session_of({deleted("a.ts").hunk(1, 0, {"-a"}), asset("b.png")}, placed({0, 1}));
  press(gone, {"2", "e"});
  CHECK(gone.state.message == "a.ts is deleted, so there is nothing to open");
  CHECK(std::holds_alternative<std::monostate>(gone.action));
  press(gone, {"j", "e"});
  CHECK(std::get<OpenFile>(gone.action).line == 1);
}
}
