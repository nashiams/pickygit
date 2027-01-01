#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
#include "tui/hono.hpp"
#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
std::string number(const KeySession& session) {
  return "#" + std::to_string(session.state.at[plan_panel] + 1);
}

KeySession many_files(std::uint32_t count) {
  std::vector<ChangedFile> files{};
  std::vector<std::uint32_t> commits{};
  for (std::uint32_t at = 0; at < count; ++at) {
    const std::string path =
        "src/part" + std::to_string(at / 40) + "/file" + std::to_string(at) + ".ts";
    files.push_back(Change(path).hunk(1, 1, {" a", "-b", "+c", " d"}));
    commits.push_back(at / 4);
  }
  return session_of(files, placed(commits));
}

KeySession hidden_hunks(std::uint32_t count) {
  Change file = Change("a.ts").hunk(1, 1, {"-x", "+y"});
  for (std::uint32_t at = 1; at <= count; ++at) {
    file.hunk(20 * at, 20 * at, {" f {", "-  b", "+    b", " }"});
  }
  KeySession session = session_of({file}, placed(std::vector<std::uint32_t>(count + 1)));
  press(session, {"enter", "ctrl+w"});
  return session;
}

std::chrono::nanoseconds best_press(const KeySession& session, const std::string& key) {
  std::chrono::nanoseconds best = std::chrono::nanoseconds::max();
  for (int run = 0; run < 5; ++run) {
    State state = session.state;
    const auto start = std::chrono::steady_clock::now();
    Turn turn = pressed(std::move(state), key);
    if (std::holds_alternative<Step>(turn.action)) {
      const Plan planned = turn.state.planned;
      turn.state = reopened(std::move(turn.state), session.files, links_of(session.files),
                            slots_of(session.files), planned, session.style);
    }
    const std::string text = render(turn.state, {160, 45});
    best = std::min(best, std::chrono::duration_cast<std::chrono::nanoseconds>(
                              std::chrono::steady_clock::now() - start));
    CHECK(!text.empty());
  }
  return best;
}
}

TEST_CASE("the plan's two-minute walk on a real change") {
  KeySession session = session_of(hono().files, hono().plan);
  session.state = saved_screen(View::normal);
  CHECK(bar(session) ==
        "Looks right: x | Hunk in the wrong place: enter | Comment: c | Apply: m | All: ?");
  const std::string first = number(session);
  press(session, {"x"});
  CHECK(session.state.message == "✓ " + first + " reviewed · next that changes existing code: " +
                                     number(session) + " · undo: z");
  CHECK(number(session) != first);
  CHECK(session.state.reviewed == 1);
  press(session, {"enter"});
  CHECK(session.state.message.starts_with("hunk 1 of "));
  CHECK(bar(session) == "Next change: l | This one's misplaced: space | Back: esc");
  press(session, {"l", "space"});
  CHECK(session.state.message == "1 hunk selected · a switches to single lines");
  CHECK(bar(session) == "Move it: ctrl+p | Leave it out: d | Cancel: esc");
  CHECK(approved("inside", as_drafts(session.state)));
  press(session, {"ctrl+p"});
  CHECK(bar(session) == "Execute: enter | Close: esc");
  CHECK(approved("places", as_drafts(session.state)));
  choose(session, "Move to " + first + " ");
  CHECK(session.state.message ==
        "Moved 1 hunk to " + first + " · its ✓ cleared because it changed · undo: z");
  CHECK(session.state.focus == Panel::plan);
  CHECK(number(session) == first);
  CHECK(session.state.reviewed == 0);
  State moved = as_drafts(session.state);
  moved.plan.front().title = "chore: update pnpm-lock";
  CHECK(approved("moved", moved));
  press(session, {"z", "z"});
  CHECK(session.history.now.plan == hono().plan);
}

TEST_CASE("a key answers far under 100 ms on 20,000 files" * doctest::test_suite("heavy")) {
  const KeySession small = many_files(5000);
  const KeySession large = many_files(20000);
  for (const std::string key : {"j", "x", "d", "s", "ctrl+k", "r", "enter", "2", "ctrl+s", "+"}) {
    const auto few = best_press(small, key);
    const auto many = best_press(large, key);
    MESSAGE(key << ": " << few.count() / 1000 << " us, " << many.count() / 1000 << " us");
    CHECK_MESSAGE(many < std::chrono::milliseconds(100), key);
    CHECK_MESSAGE(many < few * 8 + std::chrono::milliseconds(1), key);
  }
}

TEST_CASE("l answers far under 100 ms past thousands of hidden hunks" *
          doctest::test_suite("heavy")) {
  const auto few = best_press(hidden_hunks(2000), "l");
  const auto many = best_press(hidden_hunks(8000), "l");
  MESSAGE("l: " << few.count() / 1000 << " us, " << many.count() / 1000 << " us");
  CHECK(many < std::chrono::milliseconds(100));
  CHECK(many < few * 8 + std::chrono::milliseconds(1));
}
}
