#include <doctest/doctest.h>

#include <string>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "edits.hpp"
#include "tui/keys/session.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
const std::vector<std::string> spaces{"-  x", "+    x"};
const std::vector<std::string> indent{" f {", "-  b", "+    b", " }"};
const std::vector<std::string> real{"-x", "+y"};
}

TEST_CASE("a commit with only whitespace changes can be read with them hidden") {
  KeySession session =
      session_of({Change("a.ts").hunk(1, 1, {"-one", "+ONE"}).hunk(9, 9, spaces)}, placed({0, 1}));
  press(session, {"k", "enter", "ctrl+w"});
  CHECK(patch_of(session) == std::vector<std::string>{" a.ts"});
  for (const std::string key : {"l", "h", "j", "k", "n", "N"}) {
    press(session, {key});
    CHECK(session.state.open == 0);
    CHECK(session.state.hunk == 1);
  }
  press(session, {"space"});
  CHECK(session.state.message == "nothing to select here");
  press(session, {"e"});
  CHECK(std::get<OpenFile>(session.action).line == 9);
  press(session, {"ctrl+w", "space"});
  CHECK(session.state.message == "1 hunk selected · a switches to single lines");
}

TEST_CASE("h and l step over the hunks that ctrl+w hides, in either direction") {
  KeySession session = session_of({Change("a.ts")
                                       .hunk(1, 1, {"-a", "+A"})
                                       .hunk(9, 9, spaces)
                                       .hunk(20, 20, {"-c", "+C"})
                                       .hunk(30, 30, spaces),
                                   Change("b.ts").hunk(1, 1, spaces), asset("c.png").bytes(5),
                                   Change("d.ts").hunk(1, 1, spaces)},
                                  placed({0, 0, 0, 0, 0, 0, 0}));
  press(session, {"enter", "ctrl+w", "l"});
  CHECK(session.state.hunk == 2);
  press(session, {"h"});
  CHECK(session.state.hunk == 0);
  press(session, {"h"});
  CHECK(session.state.hunk == 0);
  press(session, {"l", "l"});
  CHECK(session.state.open == 2);
  press(session, {"space"});
  CHECK(session.state.message.starts_with("1 hunk selected"));
  press(session, {"l"});
  CHECK(session.state.open == 2);
  press(session, {"h"});
  CHECK(session.state.open == 0);
  CHECK(session.state.hunk == 2);
}

TEST_CASE("a file whose changes are hidden still opens at the commit's own hunk") {
  KeySession session = session_of({Change("a.ts").hunk(1, 1, {"-a", "+A"}),
                                   Change("b.ts").hunk(1, 1, {"-b", "+B"}).hunk(9, 9, spaces)},
                                  placed({1, 0, 1}));
  press(session, {"k", "enter", "ctrl+w", "n", "e"});
  CHECK(session.state.open == 1);
  CHECK(std::get<OpenFile>(session.action).line == 9);
}

TEST_CASE("l and e hold when ctrl+w hides the commit's whole part of a file") {
  const Change file = Change("a.ts").hunk(1, 1, real).hunk(20, 20, indent);
  for (const std::string key : {"l", "h", "e"}) {
    KeySession session = session_of({file}, placed({0, 1}));
    press(session, {"k", "enter", "ctrl+w", key});
    CHECK(session.state.open == 0);
    CHECK(session.state.hunk == 1);
    press(session, {"e"});
    CHECK(std::get<OpenFile>(session.action).line == 21);
  }
}

TEST_CASE("h and l never stick at a hidden hunk") {
  KeySession middle = session_of(
      {Change("a.ts").hunk(1, 1, real).hunk(20, 20, indent).hunk(40, 40, real)}, placed({0, 0, 0}));
  press(middle, {"enter", "ctrl+w", "l"});
  CHECK(middle.state.hunk == 2);
  press(middle, {"h", "h"});
  CHECK(middle.state.hunk == 0);
  KeySession all = session_of(
      {Change("a.ts").hunk(1, 1, indent).hunk(20, 20, indent), Change("b.ts").hunk(1, 1, real)},
      placed({0, 0, 0}));
  press(all, {"enter", "ctrl+w", "l", "l", "l"});
  CHECK(all.state.open == 1);
}

TEST_CASE("l stops at a file that moves as a whole when any of its hunks still shows") {
  ChangedFile whole = Change("b.ts").hunk(1, 1, indent).hunk(20, 20, real);
  whole.whole = true;
  ChangedFile hidden = Change("c.ts").hunk(1, 1, indent).hunk(20, 20, indent);
  hidden.whole = true;
  KeySession session =
      session_of({Change("a.ts").hunk(1, 1, real), whole, hidden}, placed({0, 0, 0}));
  press(session, {"enter", "ctrl+w", "l"});
  CHECK(session.state.open == 1);
  CHECK(session.state.hunk == 1);
  press(session, {"l"});
  CHECK(session.state.open == 1);
}
}
