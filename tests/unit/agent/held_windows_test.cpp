#include <doctest/doctest.h>

#include <chrono>
#include <string>
#include <thread>

#include "app/session.hpp"
#include "asked.hpp"
#include "core/base.hpp"
#include "fixture.hpp"

namespace pickygit {
TEST_CASE("a step goes through when another program lets go of plan.json after 200 ms") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string plan = repo.path() + "/.git/pickygit/plan.json";
  const int held = hold(plan);
  CHECK(held != -1);
  std::thread other([held] {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(let_go(held));
  });
  const Result<std::string> said = asked(session, {"note", "2", "why"});
  other.join();
  CHECK(said);
  CHECK(session.saved().plan.commits[1].note == "why");
  CHECK(file_text(plan) == snapshot(session.changes(), session.saved()));
}
}
