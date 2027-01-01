#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <utility>

#include "tui/hono.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
const std::string command = "npm run build && npm test";

State with(ApplyPopup popup) {
  State state = screen_of(hono().session.saved().plan, View::normal);
  popup.all = state.plan.size();
  state.popup = std::move(popup);
  return state;
}
}

TEST_CASE("apply at work") {
  CHECK(approved("apply-working",
                 with({.stage = ApplyStage::builds, .done = 1, .command = command})));
}

TEST_CASE("apply ready") {
  CHECK(approved("apply-ready", with({.stage = ApplyStage::ready, .command = command})));
}

TEST_CASE("apply ready, with everything there is to warn about") {
  State state = with({.stage = ApplyStage::ready,
                      .command = command,
                      .warnings = {"HEAD is detached: the commits go on no branch",
                                   "draft titles left: 23", "files left out, whole or in part: 2",
                                   "submodules stay empty, so a build that needs them fails"}});
  state.branch.clear();
  CHECK(approved("apply-warnings", state));
}

TEST_CASE("apply with a title and a build that fail") {
  CHECK(approved(
      "apply-problems",
      with({.stage = ApplyStage::ready,
            .problems = {
                {.what = "#2 the commit-msg hook refuses the title",
                 .lines = {"subject must start with a capital letter",
                           "all of it: /srv/hono/.git/pickygit/apply/logs/title-2.log"}},
                {.what = "#1 the build fails",
                 .lines = {"src/middleware/language/language.ts:42:7 - error TS2304: "
                           "Cannot find name 'parseAccept'.",
                           "Found 1 error.",
                           "all of it: /srv/hono/.git/pickygit/apply/logs/build-1.log"}}}})));
}

TEST_CASE("apply with a list longer than the window scrolls") {
  ApplyPopup popup{.stage = ApplyStage::builds, .row = 20};
  for (std::size_t at = 0; at < 30; ++at) {
    popup.problems.push_back({.what = "#1 problem " + std::to_string(at), .lines = {"1 error"}});
  }
  CHECK(approved("apply-long", with(popup)));
}

TEST_CASE("apply in the smallest window keeps every word of a long line") {
  const State state = with(
      {.stage = ApplyStage::ready,
       .problems = {{.what = "#1 the build fails", .lines = {std::string(60, 'x') + " the end"}}}});
  const std::string screen = render(state, {60, 16});
  CHECK(screen.contains("│   " + std::string(51, 'x') + "│"));
  CHECK(screen.contains("│   " + std::string(9, 'x') + " the end "));
  CHECK(screen.contains(" Cancel "));
}
}
