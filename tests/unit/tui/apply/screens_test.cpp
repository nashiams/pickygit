#include <doctest/doctest.h>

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
}
