#include <doctest/doctest.h>

#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>

#include "corpus.hpp"
#include "fixture.hpp"
#include "hono.hpp"
#include "session/sessions.hpp"
#include "tui/tui.hpp"

namespace pickygit {
const Hono& hono() {
  static const Hono kept = [] {
    const Folder repo = real_change("hono", "602ee7762c..92a154668f");
    Hono made{.session = opened(repo.path()), .log = {}};
    const Ran ran = run_git(repo.path(), {"log", "-n", "12", "--abbrev=8", "--format=%h %s"});
    CHECK(ran.status == 0);
    for (const auto line : std::views::split(std::string_view(ran.out), '\n')) {
      const std::string_view text(line.begin(), line.end());
      const std::size_t space = text.find(' ');
      if (space != std::string_view::npos) {
        made.log.push_back(
            {std::string(text.substr(0, space)), std::string(text.substr(space + 1))});
      }
    }
    return made;
  }();
  return kept;
}

State screen_of(const Plan& planned, View view) {
  State state = opened(hono().session.changes().files, planned, hono().session.changes().style);
  state.view = view;
  state.repo = "hono";
  state.branch = "main";
  state.log = hono().log;
  return state;
}
}
