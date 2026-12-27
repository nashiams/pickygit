#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("the note names each speaker once and flags only the first fact") {
  State state{};
  state.view = View::full;
  state.plan = {
      PlanRow{.title = "fix(router): keep the slash",
              .facts = {.lines = {"changes 3 existing lines · 2 later commits depend on it",
                                  "imports #2, #4"},
                        .flag = true},
              .note = "check with the proxy tests too",
              .reviewed = true}};
  const std::vector<std::string> text = rows_of(render(state, {80, 24}));
  CHECK(text[1] == boxed("  title     fix(router): keep the slash", "", 78));
  CHECK(text[2] ==
        boxed("! pickygit  changes 3 existing lines · 2 later commits depend on it", "", 78));
  CHECK(text[3] == boxed("            imports #2, #4", "", 78));
  CHECK(text[4] == boxed("  you       check with the proxy tests too", "", 78));
  CHECK(text[5] == boxed("            reviewed · x unmarks it", "", 78));
  const std::vector<std::string> marks = rows_of(looks(state, {80, 24}));
  CHECK(marks[2] == "mbbmmmmmmmm" + std::string(68, ' ') + "m");
  CHECK(marks[3] == "m" + std::string(78, ' ') + "m");
  CHECK(marks[5] == "m" + std::string(12, ' ') + std::string(23, 'g') + std::string(43, ' ') + "m");
}
}
