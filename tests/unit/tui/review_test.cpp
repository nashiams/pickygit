#include <doctest/doctest.h>

#include <string>
#include <variant>
#include <vector>

#include "hono.hpp"
#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("status counts the plan, the reviewed, the problems and what is left to read") {
  State state{};
  state.repo = "hono";
  state.plan.resize(1);
  state.changing = 1;
  state.problems = 1;
  const std::vector<std::string> one = left_side(state);
  CHECK(one[1] == boxed("hono → detached HEAD"));
  CHECK(one[2] == boxed("1 problem · 1 planned · 0 reviewed"));
  CHECK(one[3] == boxed("start with the 1 that changes existing code"));
  CHECK(one[4] == boxed("nothing written yet · apply: m"));
  CHECK(one[17] == boxed("1 commit to create · nothing written yet"));
  state.branch = "main";
  state.plan.resize(3);
  state.reviewed = 1;
  state.changing = 2;
  state.problems = 2;
  const std::vector<std::string> some = left_side(state);
  CHECK(some[1] == boxed("hono → main"));
  CHECK(some[2] == boxed("2 problems · 3 planned · 1 reviewed"));
  CHECK(some[3] == boxed("2 left that change existing code"));
  CHECK(some[17] == boxed("3 commits to create · nothing written yet"));
  state.changing = 1;
  CHECK(left_side(state)[3] == boxed("1 left that changes existing code"));
  state.changing = 0;
  state.problems = 0;
  CHECK(left_side(state)[2] == boxed("3 planned · 1 reviewed · no problems"));
  CHECK(left_side(state)[3] == boxed("nothing left that changes existing code"));
}

TEST_CASE("the review screen draws a real plan in each view") {
  CHECK(approved("review", saved_screen(View::normal)));
  CHECK(approved("review-half", saved_screen(View::half)));
  CHECK(approved("review-full", saved_screen(View::full)));
}

TEST_CASE("the key list opens over the screen") {
  State state = saved_screen(View::normal);
  state.popup = key_list(Panel::plan);
  std::get<Menu>(state.popup).at = 2;
  CHECK(approved("keys", state));
}

TEST_CASE("a prompt shows the end of what is typed and the cursor") {
  State state = saved_screen(View::normal);
  state.popup = Prompt{.title = "Comment on #1",
                       .text =
                           "the cookie helper moves here, so the middleware that reads it "
                           "has to land after this commit"};
  CHECK(approved("prompt", state));
}
}
