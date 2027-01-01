#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Lines = std::vector<std::string>;

Change one(const std::string& path, const std::vector<std::string>& uses = {}) {
  return Change(path).uses(uses).hunk(1, 1, {"-old", "+new"});
}

void put_cursor(KeySession& session, std::size_t commit) {
  const std::size_t at = session.state.at[plan_panel];
  press(session, Lines(std::max(at, commit) - std::min(at, commit), commit > at ? "k" : "j"));
}

Lines follow(KeySession& session) {
  Lines told{};
  while (session.state.problems > 0 && told.size() < 9) {
    const auto red = std::ranges::find_if(session.state.plan,
                                          [](const PlanRow& row) { return !row.problem.empty(); });
    REQUIRE(red != session.state.plan.end());
    const std::string words = red->problem.substr(red->problem.find(" · ") + 4);
    const std::string key = words.substr(words.find(": ") + 2);
    const std::string number = words.substr(words.rfind('#') + 1);
    const auto here = static_cast<std::size_t>(red - session.state.plan.begin());
    const bool named = words.contains('#');
    const std::string digits = number.substr(0, number.find_first_not_of("0123456789"));
    put_cursor(session, named ? to_number<std::size_t>(digits).value_or(0) - 1 : here);
    press(session, {key.substr(0, key.find(' '))});
    told.push_back(words);
  }
  return told;
}
}

TEST_CASE("following the key each problem names ends with no problem") {
  KeySession later = linked_session({one("a.ts", {"b.ts"}), one("b.ts")}, placed({0, 1}));
  CHECK(later.state.plan[0].problem == "needs #2 first · move it up: ctrl+k");
  CHECK(follow(later) == Lines{"move it up: ctrl+k"});
  CHECK(laid_out(later) == Lines{"#1 b.ts:1", "#2 a.ts:1"});

  KeySession apart =
      linked_session({one("a.ts", {"b.ts"}), one("b.ts", {"a.ts"}), one("c.ts"), one("d.ts")},
                     placed({0, 3, 1, 2}));
  CHECK(apart.state.plan[0].problem == "needs #4, which needs it too · move #4 down: ctrl+j");
  CHECK(follow(apart) ==
        Lines{"move #4 down: ctrl+j", "move #3 down: ctrl+j", "squash them: s on #2"});
  CHECK(laid_out(apart) == Lines{"#1 a.ts:1 b.ts:1", "#2 c.ts:1", "#3 d.ts:1"});

  KeySession ring = linked_session(
      {one("a.ts", {"b.ts"}), one("b.ts", {"c.ts"}), one("c.ts", {"a.ts"})}, placed({0, 1, 2}));
  CHECK(follow(ring) == Lines{"squash them: s on #2", "squash them: s on #2"});
  CHECK(laid_out(ring) == Lines{"#1 a.ts:1 b.ts:1 c.ts:1"});
}

TEST_CASE("a commit with a problem gets a red cross, and one with no changed line a 0") {
  KeySession session =
      linked_session({one("a.ts", {"b.ts"}), one("b.ts"), Change("c.ts")}, placed({0, 1, 2}));
  press(session, {"k"});
  const Lines text = left_side(session.state);
  const auto red =
      std::ranges::find_if(text, [](const std::string& row) { return row.starts_with("│#1 ✗ "); });
  REQUIRE(red != text.end());
  const Lines marks = rows_of(looks(session.state, {160, 45}));
  CHECK(marks[static_cast<std::size_t>(red - text.begin())].substr(1, 6) == "mmmbbb");
  CHECK(std::ranges::any_of(text, [](const std::string& row) {
    return row.starts_with("│#3 ") && row.ends_with(" 0│");
  }));
}

TEST_CASE("a commit that needs two others of its ring is squashed with both") {
  const std::vector<Change> files{one("a.ts", {"b.ts", "c.ts"}), one("b.ts", {"a.ts"}),
                                  one("c.ts", {"a.ts"}), one("d.ts")};
  KeySession session = linked_session({files[0], files[1], files[2]}, placed({0, 1, 2}));
  CHECK(session.state.plan[0].problem == "needs #2, which needs it too · squash them: s on #2");
  CHECK(follow(session) == Lines{"squash them: s on #2", "squash them: s on #2"});
  CHECK(laid_out(session) == Lines{"#1 a.ts:1 b.ts:1 c.ts:1"});

  KeySession apart = linked_session(files, placed({0, 2, 3, 1}));
  CHECK(apart.state.plan[0].problem == "needs #3, which needs it too · move #3 down: ctrl+j");
  CHECK(follow(apart) == Lines{"move #3 down: ctrl+j", "squash them: s on #2",
                               "move #3 down: ctrl+j", "squash them: s on #2"});
  CHECK(laid_out(apart) == Lines{"#1 a.ts:1 b.ts:1 c.ts:1", "#2 d.ts:1"});
}

TEST_CASE("a commit fixes its ring first and then moves above the commit outside it") {
  KeySession session = linked_session(
      {one("a.ts", {"b.ts"}), one("b.ts", {"a.ts", "c.ts"}), one("c.ts"), one("d.ts")},
      placed({0, 3, 1, 2}));
  CHECK(session.state.plan[0].problem == "needs #4, which needs it too · move #4 down: ctrl+j");
  CHECK(follow(session) == Lines{"move #4 down: ctrl+j", "move #3 down: ctrl+j",
                                 "squash them: s on #2", "move it up: ctrl+k"});
  CHECK(laid_out(session) == Lines{"#1 c.ts:1", "#2 a.ts:1 b.ts:1", "#3 d.ts:1"});

  KeySession outside = linked_session(
      {one("a.ts", {"b.ts", "c.ts"}), one("b.ts", {"a.ts"}), one("c.ts")}, placed({0, 1, 2}));
  CHECK(outside.state.plan[0].problem == "needs #2, which needs it too · squash them: s on #2");
  CHECK(follow(outside) == Lines{"squash them: s on #2", "move it up: ctrl+k"});
  CHECK(laid_out(outside) == Lines{"#1 c.ts:1", "#2 a.ts:1 b.ts:1"});
}

TEST_CASE(
    "in the smallest window the note of a commit that needs a left-out file ends with the key") {
  const auto note = [](const std::string& path) {
    Plan planned = placed({0, 0});
    planned.spots[0] = {Spot{.held = Held::left_out}};
    const KeySession session = linked_session(
        {added(path).hunk(0, 1, {"+a"}), one("apps/web/render.ts", {path})}, planned);
    const Lines rows = rows_of(render(session.state, {60, 16}));
    const std::string edge = "│";
    Lines shown{};
    for (const std::size_t at : {2U, 3U, 4U, 5U}) {
      const std::size_t start = rows[at].rfind(edge, rows[at].size() - edge.size() - 1);
      shown.push_back(rows[at].substr(start + edge.size()));
    }
    return shown;
  };
  CHECK(note("libs/api/automator/aa-core.ts") ==
        Lines{"! pickygit  needs libs/api/automa…│", "             is left out · place i│",
              "            t: ctrl+p in [2]      │", "  you       not reviewed yet · x …│"});
  CHECK(note("lib/core.ts") ==
        Lines{"! pickygit  needs lib/core.ts:0, w│", "            hich is left out · pla│",
              "            ce it: ctrl+p in [2]  │", "  you       not reviewed yet · x …│"});
}

TEST_CASE("files with unplaced lines come first, and the cursor stays on its file") {
  KeySession session = session_of({one("a.ts"), one("lib/b.ts"), one("lib/c.ts"), one("z.ts")},
                                  placed({0, 0, 0, 0}));
  press(session, {"2", "j", "j", "j"});
  CHECK(session.state.files[session.state.open].new_path == "lib/c.ts");
  press(session, {"ctrl+p"});
  choose(session, "Move back to Files");
  const std::vector<std::string> text = left_side(session.state);
  CHECK(text[7] == boxed("▼ lib"));
  CHECK(text[8] == boxed("  M c.ts", "?"));
  CHECK(text[9] == boxed("M a.ts", "#1"));
  CHECK(text[10] == boxed("▼ lib"));
  CHECK(text[11] == boxed("  M b.ts", "#1"));
  CHECK(text[12] == boxed("M z.ts", "#1"));
  CHECK(session.state.at[files_panel] == 1);
  CHECK(session.state.files[session.state.open].new_path == "lib/c.ts");
  press(session, {"z"});
  CHECK(session.state.at[files_panel] == 3);
}

TEST_CASE("waits that no order can keep are counted as warnings, not as problems") {
  std::vector<Change> loop;
  std::vector<std::uint32_t> commits;
  for (const std::uint32_t at : plan_detail::indexes(17)) {
    loop.push_back(one("f" + std::to_string(at), {"f" + std::to_string((at + 1) % 17)}));
    commits.push_back(at);
  }
  const KeySession session = linked_session(loop, placed(commits));
  CHECK(session.state.problems == 0);
  CHECK(session.state.warnings == 16);
  CHECK(session.state.plan[0].facts.lines.back() == "may not run before #2");
  CHECK(rows_of(render(session.state, {124, 36}))[2].contains(
      "17 planned · 0 reviewed · 16 warnings"));
}
}
