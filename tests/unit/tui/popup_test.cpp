#include <doctest/doctest.h>

#include <variant>

#include "hono.hpp"
#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("the key list opens over the screen") {
  State state = screen_of(hono().session.saved().plan, View::normal);
  state.popup = key_list(Panel::plan);
  std::get<Menu>(state.popup).at = 2;
  CHECK(approved("keys", state));
}

TEST_CASE("a prompt shows the end of what is typed and the cursor") {
  State state = screen_of(hono().session.saved().plan, View::normal);
  state.popup = Prompt{.title = "Comment on #1",
                       .text =
                           "the cookie helper moves here, so the middleware that reads it "
                           "has to land after this commit"};
  CHECK(approved("prompt", state));
}
}
