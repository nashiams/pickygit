#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "sessions.hpp"

namespace pickygit {
TEST_CASE("a save that fails changes neither the plan nor what undo and redo do") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  const Plan start = session.history.now.plan;
  took(session, Edit{SetNote{.commit = 0, .note = "one"}});
  const SavedPlan one = session.history.now;
  took(session, Edit{SetNote{.commit = 0, .note = "two"}});
  const Plan two = session.history.now.plan;
  took(session, Undo{});
  const SavedPlan before = session.history.now;
  CHECK(before.plan == one.plan);
  const std::string temp = repo.path() + "/.git/pickygit/plan.json.tmp";
  write_file(temp + "/keep", "");
  const std::vector<Step> steps{Edit{SetNote{.commit = 0, .note = "three"}}, Undo{}, Redo{}};
  for (const Step& step : steps) {
    CHECK(usage_error(take(session, step)) == "cannot write .git/pickygit/plan.json: " + not_empty);
    CHECK(session.history.now == before);
  }
  remove_file(temp + "/keep");
  remove_file(temp);
  took(session, Redo{});
  CHECK(session.history.now.plan == two);
  took(session, Undo{});
  took(session, Undo{});
  CHECK(session.history.now.plan == start);
  CHECK(opened(repo.path()).history.now == session.history.now);
}
}
