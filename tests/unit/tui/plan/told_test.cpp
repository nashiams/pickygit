#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Lines = std::vector<std::string>;

void from_outside(KeySession& session, const Edit& edit) {
  REQUIRE(take_step(slots_of(session.files), session.history, Step{edit}));
  session.state = reopened(std::move(session.state), session.files, session.links,
                           slots_of(session.files), session.history.now.plan, session.style);
}

std::string row(const KeySession& session, std::size_t at) { return left_side(session.state)[at]; }

bool noted(const KeySession& session, const std::string& text) {
  return render(session.state, {160, 45}).contains(text);
}
}

TEST_CASE("the status, the list and the note follow what moves no line") {
  KeySession session = four();
  const std::string draft = session.state.plan[1].title;
  CHECK(row(session, 2) == boxed("4 planned · 0 reviewed · no problems"));
  CHECK(row(session, 3) == boxed("start with the 2 that change existing code"));
  CHECK(row(session, 20).starts_with("│#2   " + draft));
  CHECK(noted(session, "title     " + draft + " · draft"));
  press(session, {"x"});
  CHECK(row(session, 2) == boxed("4 planned · 1 reviewed · no problems"));
  CHECK(row(session, 3) == boxed("1 left that changes existing code"));
  CHECK(row(session, 20).starts_with("│#2 ✓ " + draft));
  press(session, {"j"});
  CHECK(noted(session, "reviewed · x unmarks it"));
  press(session, {"x"});
  CHECK(row(session, 2) == boxed("4 planned · 0 reviewed · no problems"));
  CHECK(row(session, 20).starts_with("│#2   " + draft));
  CHECK(noted(session, "not reviewed yet · x marks it reviewed"));
  press(session, {"r", "!", "enter"});
  CHECK(row(session, 20).starts_with("│#2   " + draft + "! "));
  CHECK(!noted(session, " · draft"));
  press(session, {"c", "w", "h", "y", "enter"});
  CHECK(noted(session, "you       comment: why"));
  press(session, {"R"});
  from_outside(session, Reword{1, "fix: a new title", "with a body"});
  CHECK(row(session, 20).starts_with("│#2   fix: a new title "));
  from_outside(session, SetNote{.commit = 1, .note = "read this first"});
  CHECK(noted(session, "agent     read this first"));
  CHECK(noted(session, "you       comment: why"));
}

TEST_CASE("a note that starts with ! flags its commit in the list, until the note changes") {
  KeySession session = four();
  const std::string draft = session.state.plan[1].title;
  CHECK(row(session, 20).starts_with("│#2   " + draft));
  from_outside(session, SetNote{.commit = 1, .note = "! look twice"});
  CHECK(row(session, 20).starts_with("│#2 ! " + draft));
  press(session, {"ctrl+s"});
  choose(session, "flagged");
  CHECK(session.state.listed == std::vector<std::uint32_t>{1});
  from_outside(session, SetNote{.commit = 1, .note = "look!"});
  CHECK(session.state.listed.size() == 4);
  CHECK(row(session, 20).starts_with("│#2   " + draft));
}

TEST_CASE("the flagged list holds a commit that deletes a file and one whose note starts with !") {
  KeySession session =
      session_of({added("a.ts").hunk(0, 1, {"+a"}), added("b.ts").hunk(0, 1, {"+b"}),
                  deleted("c.ts").hunk(1, 0, {"-c"})},
                 placed({0, 1, 2}));
  from_outside(session, SetNote{.commit = 1, .note = "! look twice"});
  press(session, {"ctrl+s"});
  choose(session, "flagged");
  CHECK(session.state.listed == std::vector<std::uint32_t>{1, 2});
}

TEST_CASE("the note stays while the status or the log has the focus, and not in the files panel") {
  KeySession session = four();
  press(session, {"1"});
  CHECK(noted(session, "Note #2"));
  press(session, {"4"});
  CHECK(noted(session, "Note #2"));
  press(session, {"2"});
  CHECK(!noted(session, "Note #"));
}

TEST_CASE("esc in the files panel drops the selection") {
  KeySession session = four();
  press(session, {"2", "space", "esc"});
  CHECK(session.state.selected.empty());
  CHECK(session.state.focus == Panel::files);
  press(session, {"space", "enter", "esc", "esc"});
  CHECK(session.state.selected.empty());
  CHECK(session.state.focus == Panel::files);
}

TEST_CASE("d on the plan leaves its commit out, whatever is selected elsewhere") {
  KeySession session = four();
  press(session, {"2", "j", "j", "space", "3", "d", "d"});
  CHECK(laid_out(session) ==
        Lines{"#1 b.ts:0", "#2 c.ts:5", "#3 lib/d.ts:0", "left out a.ts:1 a.ts:20"});
  CHECK(session.state.at[plan_panel] == 1);
  KeySession folder = four();
  press(folder, {"2", "j", "j", "j", "3", "d", "d"});
  CHECK(laid_out(folder) == laid_out(session));
  KeySession picked = four();
  press(picked, {"2", "j", "j", "space", "k", "d", "d"});
  CHECK(picked.state.message == "Left out 1 hunk · it stays on disk · undo: z");
  CHECK(laid_out(picked) ==
        Lines{"#1 b.ts:0", "#2 a.ts:1 a.ts:20", "#3 lib/d.ts:0", "left out c.ts:5"});
}

TEST_CASE("the places are named from the first hunk selected") {
  KeySession session = four();
  press(session, {"2", "j", "j", "space", "k", "k", "space", "ctrl+p"});
  CHECK(std::get<Menu>(session.state.popup).title == "Patch options");
  choose(session, "Move to a new commit below #2");
  CHECK(session.state.message == "Moved 3 hunks to a new commit, #2 · undo: z");
  CHECK(laid_out(session) == Lines{"#1 b.ts:0", "#2 a.ts:1 a.ts:20 c.ts:5", "#3 lib/d.ts:0"});
}

TEST_CASE("the box says which commit it is about") {
  KeySession session = four();
  press(session, {"c"});
  CHECK(std::get<Prompt>(session.state.popup).title == "Comment on #2");
  CHECK(std::get<Prompt>(session.state.popup).text.empty());
}

TEST_CASE("a plan that shrank keeps the cursor on a commit") {
  KeySession session = four();
  press(session, {"k", "k"});
  CHECK(session.state.at[plan_panel] == 3);
  const State state = reopened(session.state, session.files, session.links, slots_of(session.files),
                               placed({1, 1, 0, 1, 1}), Style{});
  CHECK(state.at[plan_panel] == 1);
  CHECK(state.plan.size() == 2);
  std::vector<ChangedFile> files = session.files;
  files[3].diff.hunks[0].lines[0] = "+other";
  const State other = reopened(session.state, files, no_links(files), slots_of(files),
                               placed({1, 1, 0, 1, 1}), Style{});
  CHECK(other.at[plan_panel] == 1);
}

TEST_CASE("a filter that hides the cursor's commit goes to the next one up, or the last") {
  KeySession session = four();
  press(session, {"x", "j", "ctrl+s"});
  CHECK(session.state.at[plan_panel] == 1);
  choose(session, "unreviewed");
  CHECK(session.state.at[plan_panel] == 2);
  KeySession top = four();
  press(top, {"k", "k", "x", "k", "k", "k", "ctrl+s"});
  CHECK(top.state.at[plan_panel] == 3);
  choose(top, "unreviewed");
  CHECK(top.state.at[plan_panel] == 2);
}

TEST_CASE("inside a commit the plan panel lists its files, and only then") {
  KeySession session = session_of(
      {Change("m.ts").hunk(1, 1, {"-m", "+M"}), Change("lib/n.ts").hunk(1, 1, {"-n", "+N"})},
      placed({0, 0}));
  press(session, {"enter"});
  CHECK(noted(session, "[3]-Plan › #1"));
  CHECK(row(session, 17) == boxed("M m.ts"));
  CHECK(row(session, 18) == boxed("M lib/n.ts"));
  CHECK(
      rows_of(looks(session.state, {160, 45}))[18].starts_with("mw" + std::string(61, ' ') + "m"));
  press(session, {"2", "enter"});
  CHECK(!noted(session, "[3]-Plan ›"));
  press(session, {"n"});
  CHECK(session.state.open == 0);
  CHECK(session.state.at[files_panel] == 2);
  press(session, {"N"});
  CHECK(session.state.at[files_panel] == 1);
}

TEST_CASE("the filter gives way once no commit fits it") {
  KeySession session = four();
  press(session, {"ctrl+s"});
  choose(session, "unreviewed");
  press(session, {"x", "x", "x"});
  CHECK(session.state.listed == std::vector<std::uint32_t>{0});
  CHECK(row(session, 17) == boxed("1 of 4 commits · unreviewed"));
  press(session, {"x"});
  CHECK(session.state.listed.size() == 4);
  CHECK(row(session, 17) == boxed("4 commits to create · nothing written yet"));
}

TEST_CASE("/ finds a log row by its id or its subject") {
  KeySession session = four();
  session.state.log = {{"1a", "one"}, {"2b", "Zoo A"}, {"3c", "three"}};
  const auto found = [&session](const Lines& letters) {
    press(session, {"4", "/"});
    press(session, letters);
    press(session, {"enter"});
    return session.state.at[3];
  };
  CHECK(found({"2", "b", "space", "z"}) == 1);
  CHECK(found({"3", "C"}) == 2);
  CHECK(found({"1", "a"}) == 0);
  CHECK(found({"Z", "O"}) == 1);
  CHECK(found({"o", "space", "a"}) == 1);
  press(session, {"3", "/", "#", "1", "space", "enter"});
  CHECK(session.state.message == "match 1 of 1 · next match: / then enter");
  CHECK(session.state.at[plan_panel] == 0);
  press(session, {"3", "/"});
  type(session, session.state.plan[2].title);
  press(session, {"enter"});
  CHECK(session.state.at[plan_panel] == 2);
  press(session, {"2", "/", "l", "i", "b", "/", "enter"});
  CHECK(session.state.message == "match 1 of 1 · next match: / then enter");
  CHECK(session.state.open == 3);
}
}
