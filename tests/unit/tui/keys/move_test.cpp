#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "tui/keys/session.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Keys = std::vector<std::string>;
using Lines = std::vector<std::string>;

std::pair<std::size_t, std::size_t> at_line(const KeySession& session) {
  return {session.state.hunk, session.state.at[patch_panel]};
}
}

TEST_CASE("j and k walk the plan as it's drawn and open each commit's first file") {
  KeySession session = four();
  CHECK(session.state.at[plan_panel] == 1);
  press(session, {"j"});
  CHECK(session.state.at[plan_panel] == 0);
  CHECK(session.state.open == 1);
  press(session, {"down"});
  CHECK(session.state.at[plan_panel] == 0);
  press(session, {"k", "up"});
  CHECK(session.state.at[plan_panel] == 2);
  CHECK(session.state.open == 2);
  press(session, {"down"});
  CHECK(session.state.at[plan_panel] == 1);
  press(session, {"up"});
  press(session, {"k", "k"});
  CHECK(session.state.at[plan_panel] == 3);
  CHECK(session.state.open == 3);
}

TEST_CASE("enter goes into a commit, h and l step its hunks, and esc comes back") {
  KeySession session = four();
  press(session, {"enter"});
  CHECK(session.state.focus == Panel::patch);
  CHECK(session.state.message == "hunk 1 of 2 · 2 of them change existing lines");
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{0, 1});
  press(session, {"l"});
  CHECK(session.state.message == "hunk 2 of 2 · 2 of them change existing lines");
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{1, 0});
  press(session, {"l"});
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{1, 0});
  press(session, {"h"});
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{0, 1});
  press(session, {"esc"});
  CHECK(session.state.focus == Panel::plan);
  CHECK(session.state.message.empty());
}

TEST_CASE("j and k cross from one hunk to the next in a patch") {
  KeySession session = four();
  press(session, {"enter", "k", "k"});
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{0, 0});
  press(session, {"j", "j", "j", "j"});
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{1, 0});
  press(session, {"j", "j"});
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{1, 1});
  press(session, {"k", "k"});
  CHECK(at_line(session) == std::pair<std::size_t, std::size_t>{0, 3});
}

TEST_CASE("n and N step a commit's files, and every file from the files panel") {
  KeySession session =
      session_of({Change("a.ts").hunk(1, 1, {"-a", "+A"}), added("b.ts").hunk(0, 1, {"+b"}),
                  added("c.ts").hunk(0, 1, {"+c"})},
                 placed({0, 1, 0}));
  press(session, {"enter", "n"});
  CHECK(session.state.open == 2);
  CHECK(session.state.message == "hunk 2 of 2 · 1 of them changes existing lines");
  press(session, {"n"});
  CHECK(session.state.open == 2);
  press(session, {"N"});
  CHECK(session.state.open == 0);
  press(session, {"2", "enter"});
  CHECK(session.state.message == "hunk 1 of 1 · 1 of them changes existing lines");
  press(session, {"n"});
  CHECK(session.state.open == 1);
  CHECK(session.state.message == "hunk 1 of 1 · 0 of them change existing lines");
  press(session, {"esc"});
  CHECK(session.state.focus == Panel::files);
  CHECK(session.state.at[files_panel] == 1);
}

TEST_CASE("the numbers and tab go to a panel, and the files panel opens what it's on") {
  KeySession session = four();
  press(session, {"tab"});
  CHECK(session.state.focus == Panel::commits);
  press(session, {"tab"});
  CHECK(session.state.focus == Panel::status);
  press(session, {"tab"});
  CHECK(session.state.focus == Panel::files);
  CHECK(session.state.open == 0);
  press(session, {"j", "j", "j"});
  CHECK(session.state.tree[session.state.at[files_panel]].folder);
  CHECK(session.state.open == 3);
  press(session, {"3"});
  CHECK(session.state.focus == Panel::plan);
  CHECK(session.state.at[plan_panel] == 1);
  CHECK(session.state.open == 0);
  press(session, {"4"});
  CHECK(session.state.focus == Panel::commits);
  press(session, {"1"});
  CHECK(session.state.focus == Panel::status);
}

TEST_CASE("the files panel shows a file's whole patch, each hunk tagged with its commit") {
  KeySession session = four();
  press(session, {"enter", "l", "a", "space", "ctrl+p"});
  choose(session, "Move to #3");
  press(session, {"2"});
  CHECK(patch_of(session) == Lines{" a.ts", " @@ -1,3 +1,3 @@ #2", " one", "-two", "+TWO", " three",
                                   " @@ -20,1 +20,1 @@ #2 #3", "-far", "+FAR"});
}

TEST_CASE("the log moves its own cursor") {
  KeySession session = four();
  session.state.log = {{"1", "one"}, {"2", "two"}};
  press(session, {"4", "j", "j"});
  CHECK(session.state.at[3] == 1);
  press(session, {"k"});
  CHECK(session.state.at[3] == 0);
  CHECK(session.state.open == 0);
}

TEST_CASE("a key that isn't offered does nothing, and q and ctrl+c quit from anywhere") {
  for (const std::string key : {"Q", "5", "0", "ctrl+g", "", "enterr", "backspace"}) {
    KeySession session = four();
    session.state.message = "kept";
    press(session, {key});
    CHECK(session.state.message == "kept");
    CHECK(std::holds_alternative<std::monostate>(session.action));
  }
  for (const Keys& keys : {Keys{"q"}, Keys{"ctrl+c"}, Keys{"enter", "q"}, Keys{"/", "ctrl+c"},
                           Keys{"?", "ctrl+c"}, Keys{"1", "q"}}) {
    KeySession session = four();
    press(session, keys);
    CHECK(std::holds_alternative<Quit>(session.action));
  }
}

TEST_CASE("every key the list offers does something, in every panel") {
  for (const Panel panel :
       {Panel::status, Panel::files, Panel::plan, Panel::commits, Panel::patch}) {
    for (const Choice& choice : key_list(panel).choices) {
      KeySession session = four();
      session.state.log = {{"1", "one"}};
      if (panel == Panel::patch) {
        press(session, {"enter", "l"});
      } else {
        press(session, {std::to_string(static_cast<int>(panel) + 1)});
      }
      session.state.message.clear();
      const std::string before = looks(session.state, {124, 36});
      const std::string text = render(session.state, {124, 36});
      press(session, {choice.key});
      const bool answered = looks(session.state, {124, 36}) != before ||
                            render(session.state, {124, 36}) != text ||
                            !std::holds_alternative<std::monostate>(session.action);
      CHECK_MESSAGE(answered, choice.key);
    }
  }
}

TEST_CASE("m says apply comes later, and no list offers it") {
  KeySession session = four();
  press(session, {"m"});
  CHECK(session.state.message == "apply comes in 0.3.0; nothing is written yet");
  CHECK(std::holds_alternative<std::monostate>(session.action));
}

TEST_CASE("an empty change answers every key without a plan") {
  for (const std::string panel : {"1", "2", "3", "4"}) {
    for (const std::string key :
         {"j", "k", "enter", "esc", "space", "ctrl+p", "d", "x", "s", "ctrl+j", "ctrl+k", "r", "R",
          "c", "e", "z", "tab", "ctrl+s", "}"}) {
      KeySession session = session_of({}, Plan{});
      press(session, {panel, key});
      CHECK(session.state.focus != Panel::patch);
      CHECK(session.state.plan.empty());
    }
  }
  KeySession session = session_of({}, Plan{});
  press(session, {"x"});
  CHECK(session.state.message == "no uncommitted changes");
}

TEST_CASE("choosing from the key list runs that key") {
  KeySession session = four();
  press(session, {"?"});
  choose(session, "reviewed");
  CHECK(session.state.plan[1].reviewed);
  press(session, {"?", "k", "j", "j", "k", "esc"});
  CHECK(std::holds_alternative<std::monostate>(session.state.popup));
  CHECK(session.state.plan[1].reviewed);
}
}
