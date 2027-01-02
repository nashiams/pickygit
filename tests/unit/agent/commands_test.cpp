#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "agent/commands.hpp"
#include "app/session.hpp"
#include "asked.hpp"
#include "fixture.hpp"

namespace pickygit {
TEST_CASE("only a command with all its words is understood") {
  const std::vector<Asking> wrong{{},           {"show"},           {"show", "x"}, {"show", "-1"},
                                  {"show", ""}, {"show", "1", "2"}, {"redo"},      {"apply", "1"}};
  for (const Asking& words : wrong) {
    CAPTURE(words);
    CHECK_FALSE(command_of(words));
  }
}

TEST_CASE("a commit number outside the plan is refused, and nothing changes") {
  const Folder repo = linter_change();
  Session session = opened(repo.path());
  const std::string log = log_of(repo);
  CHECK(refused(session, {"show", "0"}) == "there is no commit 0, the plan has 5");
  CHECK(refused(session, {"show", "6"}) == "there is no commit 6, the plan has 5");
  CHECK(log_of(repo) == log);
}
}
