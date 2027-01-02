#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("the note names each speaker once and flags only the first fact and a marked note") {
  State state{};
  state.view = View::full;
  state.plan = {
      PlanRow{.title = "fix(router): keep the slash",
              .facts = {.lines = {"changes 3 existing lines · 2 later commits depend on it",
                                  "needs #2, #4"},
                        .flag = true},
              .note = "check with the proxy tests too",
              .reviewed = true}};
  const std::vector<std::string> text = rows_of(render(state, {80, 24}));
  CHECK(text[1] == boxed("  title     fix(router): keep the slash", "", 78));
  CHECK(text[2] ==
        boxed("! pickygit  changes 3 existing lines · 2 later commits depend on it", "", 78));
  CHECK(text[3] == boxed("            needs #2, #4", "", 78));
  CHECK(text[4] == boxed("  agent     check with the proxy tests too", "", 78));
  CHECK(text[5] == boxed("  you       reviewed · x unmarks it", "", 78));
  const std::vector<std::string> marks = rows_of(looks(state, {80, 24}));
  CHECK(marks[2] == "mbbmmmmmmmm" + std::string(68, ' ') + "m");
  CHECK(marks[3] == "m" + std::string(78, ' ') + "m");
  CHECK(marks[5] ==
        "m  mmm" + std::string(7, ' ') + std::string(23, 'g') + std::string(43, ' ') + "m");
  state.plan[0].note = "! once pushed, it stays\nask first";
  const std::vector<std::string> flagged = rows_of(render(state, {80, 24}));
  CHECK(flagged[4] == boxed("! agent     ! once pushed, it stays", "", 78));
  CHECK(flagged[5] == boxed("            ask first", "", 78));
  CHECK(rows_of(looks(state, {80, 24}))[4].starts_with("mbbmmmmm "));
}

TEST_CASE("the note puts the problem first, and what doesn't fit gives way to the review state") {
  State state{};
  state.view = View::full;
  state.plan = {PlanRow{.title = "fix: a",
                        .facts = {.lines = {"one", "two", "three", "four", "five"}, .flag = true},
                        .problem = "needs #2 first · move it up: ctrl+k",
                        .note = "mine\n\nyours"}};
  const std::vector<std::string> all = rows_of(render(state, {80, 28}));
  CHECK(all[1] == boxed("  title     fix: a", "", 78));
  CHECK(all[2] == boxed("! pickygit  needs #2 first · move it up: ctrl+k", "", 78));
  CHECK(all[3] == boxed("!           one", "", 78));
  CHECK(all[4] == boxed("            two", "", 78));
  CHECK(all[7] == boxed("            five", "", 78));
  CHECK(all[8] == boxed("  agent     mine", "", 78));
  CHECK(all[9] == boxed("            yours", "", 78));
  CHECK(all[10] == boxed("  you       not reviewed yet · x marks it reviewed", "", 78));
  CHECK(all[11].starts_with("╰"));
  state.plan[0].comments = {"why?"};
  const std::vector<std::string> most = rows_of(render(state, {80, 28}));
  CHECK(most[10] == boxed("  you       comment: why?", "", 78));
  CHECK(most[11] == boxed("            not reviewed yet · x marks it reviewed", "", 78));
  state.plan[0].title = "fix: " + std::string(70, 'a');
  state.plan[0].problem = "needs " + std::string(70, 'b');
  const std::vector<std::string> cut = rows_of(render(state, {80, 28}));
  CHECK(cut[1] == boxed("  title     fix: " + std::string(60, 'a') + "…", "", 78));
  CHECK(cut[2] == boxed("! pickygit  needs " + std::string(60, 'b'), "", 78));
  CHECK(cut[3] == boxed("            " + std::string(10, 'b'), "", 78));
  CHECK(cut[4] == boxed("!           one", "", 78));
  CHECK(cut[10] == boxed("            yours", "", 78));
  CHECK(cut[11] == boxed("  you       not reviewed yet · x marks it reviewed …", "", 78));
  CHECK(cut[12].starts_with("╰"));
}
}
