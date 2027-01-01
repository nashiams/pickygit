#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"
#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Lines = std::vector<std::string>;

std::string numbers(std::size_t first, std::size_t last) {
  std::string out{};
  for (std::size_t line = first; line <= last; ++line) {
    out += std::to_string(line) + "\n";
  }
  return out;
}

KeySession counted() {
  ChangedFile file = Change("a.txt");
  file.diff.hunks = {hunk(5, 3, 5, 3, {" 5", "-old", "+6", " 7"}),
                     hunk(15, 2, 15, 3, {" 15", "+16", " 17"})};
  KeySession session =
      session_of({file, Change("b.txt").hunk(1, 1, {"-b", "+B"})}, placed({0, 0, 1}));
  session.text = numbers(1, 20);
  press(session, {"enter"});
  return session;
}

Lines without_heads(const KeySession& session) {
  Lines out = patch_of(session);
  std::erase_if(out, [](const std::string& row) { return row.starts_with(" @@"); });
  out.erase(out.begin());
  return out;
}

Lines bars(KeySession& session) {
  Lines out{bar(session)};
  for (const Lines& keys : {Lines{"enter"}, Lines{"space"}, Lines{"ctrl+p"},
                            Lines{"esc", "esc", "2"}, Lines{"4"}, Lines{"1"}}) {
    press(session, keys);
    out.push_back(bar(session));
  }
  return out;
}
}

TEST_CASE("more context comes from the file's text and stops at its first and last line") {
  KeySession session = counted();
  const Lines git{" 5", "-old", "+6", " 7", " 15", "+16", " 17"};
  CHECK(without_heads(session) == git);
  press(session, {"}"});
  REQUIRE(std::holds_alternative<ReadText>(session.action));
  CHECK(std::get<ReadText>(session.action).file == 0);
  CHECK(session.state.message == "4 lines of context");
  CHECK(without_heads(session) ==
        Lines{" 4", " 5", "-old", "+6", " 7", " 8", " 14", " 15", "+16", " 17", " 18"});
  press(session, {"}", "}", "}"});
  CHECK(std::holds_alternative<std::monostate>(session.action));
  CHECK(session.state.message == "7 lines of context");
  CHECK(without_heads(session) == Lines{" 1",  " 2",  " 3",  " 4",  " 5",  "-old", "+6",
                                        " 7",  " 8",  " 9",  " 10", " 11", " 12",  " 13",
                                        " 14", " 15", "+16", " 17", " 18", " 19",  " 20"});
  press(session, {"}"});
  CHECK(without_heads(session).size() == 21);
  press(session, {"{", "{", "{", "{", "{"});
  CHECK(session.state.message == "3 lines of context");
  CHECK(without_heads(session) == git);
  press(session, {"{", "{", "{"});
  CHECK(session.state.message == "0 lines of context");
  CHECK(without_heads(session) == Lines{"-old", "+6", "+16"});
  press(session, {"{"});
  CHECK(session.state.message == "0 lines of context");
}

TEST_CASE("the text is dropped when another file opens, and a failed read asks again") {
  KeySession session = counted();
  press(session, {"}"});
  CHECK(!session.state.text.empty());
  press(session, {"esc", "k"});
  CHECK(session.state.text.empty());
  session.text = "";
  press(session, {"enter", "}"});
  CHECK(std::get<ReadText>(session.action).file == 1);
  CHECK(session.state.message == "4 lines of context");
  press(session, {"}"});
  CHECK(std::get<ReadText>(session.action).file == 1);
  CHECK(session.state.message == "4 lines of context");
}

TEST_CASE("the cursor moves off a context line that is hidden") {
  KeySession session = counted();
  press(session, {"k"});
  CHECK(session.state.at[patch_panel] == 0);
  press(session, {"{", "{", "{"});
  CHECK(session.state.at[patch_panel] == 1);
}

TEST_CASE("ctrl+w hides lines that only change their spaces") {
  KeySession session =
      session_of({Change("a.ts").hunk(1, 1, {"-  a", "-b", "+\ta", "+c"})}, placed({0}));
  press(session, {"enter", "ctrl+w"});
  CHECK(session.state.message == "whitespace changes hidden");
  CHECK(without_heads(session) == Lines{"-b", "     a", "+c"});
  press(session, {"ctrl+w"});
  CHECK(session.state.message == "whitespace changes shown");
  CHECK(without_heads(session) == Lines{"-  a", "-b", "+    a", "+c"});
}

TEST_CASE("+ and _ go round the three screens and W turns side by side on and off") {
  KeySession session = four();
  CHECK(session.state.view == View::normal);
  press(session, {"+"});
  CHECK(session.state.view == View::half);
  press(session, {"+"});
  CHECK(session.state.view == View::full);
  CHECK(render(session.state, {124, 36}).contains("Old"));
  CHECK(!render(session.state, {119, 36}).contains("Old"));
  press(session, {"enter", "W"});
  CHECK(!render(session.state, {124, 36}).contains("Old"));
  press(session, {"+"});
  CHECK(session.state.view == View::normal);
  CHECK(!render(session.state, {124, 36}).contains("Old"));
  press(session, {"W"});
  CHECK(render(session.state, {124, 36}).contains("Old"));
  press(session, {"_"});
  CHECK(session.state.view == View::full);
}

TEST_CASE("/ goes to the next match in the panel and round again") {
  KeySession session = four();
  press(session, {"2", "/"});
  CHECK(std::get<Prompt>(session.state.popup).title == "Search");
  type(session, ".TS");
  press(session, {"enter"});
  CHECK(session.state.message == "match 2 of 4 · next match: / then enter");
  CHECK(session.state.open == 1);
  press(session, {"/", "enter", "/", "enter"});
  CHECK(session.state.message == "match 4 of 4 · next match: / then enter");
  CHECK(session.state.open == 3);
  press(session, {"/", "enter"});
  CHECK(session.state.message == "match 1 of 4 · next match: / then enter");
  CHECK(session.state.at[files_panel] == 0);
  press(session, {"/"});
  type(session, "ts q");
  press(session, {"enter"});
  CHECK(session.state.message == "nothing here matches ts q");
  CHECK(session.state.at[files_panel] == 0);
  press(session, {"3", "/", "#", "3", "enter"});
  CHECK(session.state.at[plan_panel] == 2);
  CHECK(session.state.open == 2);
  session.state.log = {{"1a", "one"}, {"2b", "two"}};
  press(session, {"4", "/", "t", "W", "enter"});
  CHECK(session.state.at[3] == 1);
}

TEST_CASE("/ then esc, or enter with nothing searched yet, only closes the box") {
  for (const std::string key : {"esc", "enter"}) {
    KeySession session = four();
    press(session, {"d", "/", key});
    CHECK(session.state.message.empty());
    CHECK(session.state.at[plan_panel] == 1);
    CHECK(std::holds_alternative<std::monostate>(session.state.popup));
  }
}

TEST_CASE("an empty comment stays empty after a search") {
  KeySession session = four();
  press(session, {"/", "c", "enter", "c", "enter"});
  for (const Commit& commit : session.history.now.plan.commits) {
    CHECK(commit.comments.empty());
  }
}

TEST_CASE("ctrl+s lists only the commits that fit, and the cursor stays among them") {
  KeySession session = four();
  press(session, {"j", "ctrl+s"});
  CHECK(std::get<Menu>(session.state.popup).title == "Show");
  CHECK(render(session.state, {124, 36}).contains("│  every commit"));
  choose(session, "changes existing code");
  CHECK(session.state.message == "showing: changes existing code");
  CHECK(session.state.at[plan_panel] == 1);
  CHECK(session.state.open == 0);
  CHECK(render(session.state, {124, 36}).contains("2 of 4 commits · changes existing code"));
  press(session, {"k", "k"});
  CHECK(session.state.at[plan_panel] == 2);
  press(session, {"j", "j"});
  CHECK(session.state.at[plan_panel] == 1);
  press(session, {"ctrl+s"});
  CHECK(std::get<Menu>(session.state.popup).at == 3);
  choose(session, "flagged");
  CHECK(session.state.message == "no commit fits: flagged");
  CHECK(session.state.listed.size() == 4);
  press(session, {"ctrl+s"});
  choose(session, "every commit");
  CHECK(session.state.message == "showing: every commit");
  press(session, {"ctrl+s"});
  choose(session, "unreviewed");
  press(session, {"x"});
  CHECK(session.state.listed == std::vector<std::uint32_t>{0, 2, 3});
  CHECK(session.state.at[plan_panel] == 2);
}

TEST_CASE("the bar offers what fits the moment") {
  KeySession session = four();
  CHECK(bars(session) ==
        Lines{"Looks right: x | Hunk in the wrong place: enter | Comment: c | Apply: m | All: ?",
              "Next change: l | This one's misplaced: space | Back: esc",
              "Move it: ctrl+p | Leave it out: d | Cancel: esc", "Execute: enter | Close: esc",
              "See its hunks: enter | This one's misplaced: space | Apply: m | All: ?",
              "Go to the plan: 3 | Apply: m | All: ?", "Go to the plan: 3 | Apply: m | All: ?"});
  press(session, {"2", "space", "3"});
  CHECK(bar(session).starts_with("Looks right: x"));
}

TEST_CASE("an action used twice gets its short label") {
  KeySession session = four();
  press(session, {"x"});
  CHECK(bar(session).starts_with("Looks right: x"));
  press(session, {"x"});
  CHECK(bar(session).starts_with("Reviewed: x | Hunk in the wrong place: enter"));
  press(session, {"x"});
  CHECK(session.state.uses.at("x") == 2);
  KeySession practised = four();
  for (const std::string key :
       {"3", "x", "enter", "c", "l", "space", "ctrl+p", "d", "esc", "?", "m"}) {
    practised.state.uses[key] = 2;
  }
  CHECK(bars(practised) ==
        Lines{"Reviewed: x | Open: enter | Comment: c | Apply: m | All: ?",
              "Next: l | Select: space | Back: esc", "Move: ctrl+p | Leave out: d | Cancel: esc",
              "Execute: enter | Close: esc", "Open: enter | Select: space | Apply: m | All: ?",
              "Plan: 3 | Apply: m | All: ?", "Plan: 3 | Apply: m | All: ?"});
}

TEST_CASE("reopening on a changed tree keeps the file and drops what no longer fits") {
  KeySession session = four();
  press(session, {"2", "j", "j", "enter", "space", "}"});
  session.state.text = "text";
  const std::vector<ChangedFile> files{added("aa.ts").hunk(0, 1, {"+z"}), session.files[0],
                                       session.files[2]};
  const State state = reopened(session.state, files, links_of(files), slots_of(files),
                               placed({0, 1, 1, 2}), Style{});
  CHECK(state.open == 2);
  CHECK(state.at[files_panel] == 2);
  CHECK(state.text.empty());
  CHECK(state.selected.empty());
  CHECK(state.focus == Panel::patch);
  const State gone = reopened(session.state, {}, {}, {}, Plan{}, Style{});
  CHECK(gone.focus == Panel::files);
  CHECK(gone.open == 0);
  press(session, {"esc", "esc", "4"});
  CHECK(reopened(session.state, {}, {}, {}, Plan{}, Style{}).focus == Panel::commits);
}

TEST_CASE("reopening drops the selection when a file's words or kind changed") {
  KeySession session = four();
  press(session, {"enter", "space"});
  const Plan& planned = session.history.now.plan;
  CHECK(!reopened(session.state, session.files, links_of(session.files), slots_of(session.files),
                  planned, Style{})
             .selected.empty());
  std::vector<ChangedFile> files = session.files;
  files[0].diff.hunks[0].lines[2] = "+TOO";
  files[0].diff.new_id = std::string(40, 'b');
  const State worded =
      reopened(session.state, files, links_of(files), slots_of(files), planned, Style{});
  CHECK(worded.files[0] == files[0].diff);
  CHECK(worded.selected.empty());
  CHECK(worded.tree.size() == session.state.tree.size());
  files = session.files;
  files[2].whole = true;
  const State whole = reopened(session.state, files, links_of(files), slots_of(files),
                               placed({1, 1, 0, 2, 3}), Style{});
  CHECK(!whole.slots[3].hunk);
  CHECK(whole.selected.empty());
}

TEST_CASE("an edit that failed puts the plan back and keeps the cursor's commit") {
  KeySession session = four();
  Turn turn = pressed(session.state, "ctrl+k");
  CHECK(turn.state.at[plan_panel] == 2);
  const State state = reopened(turn.state, session.files, links_of(session.files),
                               slots_of(session.files), session.history.now.plan, Style{});
  CHECK(state.at[plan_panel] == 1);
  CHECK(state.open == 0);
  CHECK(!state.plan[1].reviewed);
}
}
