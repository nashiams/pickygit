#include <doctest/doctest.h>

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "agent/commands.hpp"
#include "app/session.hpp"
#include "asked.hpp"
#include "core/edit/edit.hpp"
#include "fixture.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
std::string seen_in(const Folder& repo) {
  const std::string path = repo.path() + "/.git/pickygit/seen";
  return path_exists(path) ? file_text(path) : "nothing";
}

void check_needs_a_look(const Folder& repo) {
  const std::vector<Asking> steps{{"msg", "2", "fix: a"},
                                  {"note", "2", "why"},
                                  {"move", ".golangci.yml:12", "--to", "1"},
                                  {"undo"}};
  Session unseen = opened(repo.path());
  const std::string log = log_of(repo);
  const std::string seen = seen_in(repo);
  for (const Asking& step : steps) {
    CAPTURE(step);
    CHECK(refused(unseen, step) == look);
  }
  CHECK(refused(unseen, {"show", "99"}).starts_with("there is no commit 99"));
  CHECK(log_of(repo) == log);
  CHECK(seen_in(repo) == seen);
  for (const int n : {1, 2, 3, 4, 5}) {
    CHECK(answer(unseen, {"show", std::to_string(n)})["n"] == n);
  }
  CHECK(refused(unseen, steps[0]) == look);
  CHECK(seen_in(repo) == seen);
  REQUIRE(looked(unseen));
  Session again = opened(repo.path());
  for (const Asking& step : steps) {
    CAPTURE(step);
    CHECK(answer(again, step)["schema"] == 2);
  }
}
}

TEST_CASE("an agent that was never shown a plan can't change it") {
  const Folder repo = linter_change();
  CHECK(seen_in(repo) == "nothing");
  check_needs_a_look(repo);
}

TEST_CASE("after the files changed the agent looks again, at a plan as new or with its edits") {
  for (const bool edited : {false, true}) {
    CAPTURE(edited);
    const Folder repo = linter_change();
    Session session = agent_in(repo);
    if (edited) {
      CHECK(answer(session, {"note", "1", "mine"})["plan"] == 2);
    }
    write_file(repo.path() + "/new.txt", "one\n");
    check_needs_a_look(repo);
  }
}

TEST_CASE("after a step of the person the agent looks again") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  took(session, Edit{MarkReviewed{.commit = 2, .reviewed = true}});
  CHECK(session.saved().version == 2);
  check_needs_a_look(repo);
}

TEST_CASE("after the open screen saved the new plan first the agent looks again") {
  const Folder repo = linter_change();
  const Session agent = agent_in(repo);
  write_file(repo.path() + "/new.txt", "one\n");
  const Session screen = opened(repo.path());
  CHECK(screen.saved().version == agent.saved().version);
  check_needs_a_look(repo);
}

TEST_CASE("after a commit from outside the agent looks again, also when no file changed") {
  const Folder repo = linter_change();
  const Session agent = agent_in(repo);
  CHECK(run_git(repo.path(), {"commit", "-q", "--allow-empty", "-m", "x"}).status == 0);
  CHECK(opened(repo.path()).saved().tree == agent.saved().tree);
  check_needs_a_look(repo);
}

TEST_CASE("a step is taken back when the plan it leads to can't be kept as the one shown") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string log = log_of(repo);
  write_file(repo.path() + "/.git/pickygit/seen.tmp/keep", "");
  CHECK(refused(session, {"note", "2", "why"}).starts_with("cannot write .git/pickygit/seen: "));
  CHECK(log_of(repo) == log);
  CHECK(session.saved().version == 1);
  CHECK(opened(repo.path()).saved() == session.saved());
}

TEST_CASE("a move that empties a commit makes the agent look again, and so does its undo") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Json moved = answer(session, {"move", ".github/workflows/test.yml:47", "--to", "2"});
  CHECK(moved["to"] == 1);
  CHECK(moved.value("renumbered", false));
  const std::string log = log_of(repo);
  CHECK(refused(session, {"msg", "4", "docs: a"}) == look);
  CHECK(refused(session, {"undo"}) == look);
  CHECK(log_of(repo) == log);
  REQUIRE(looked(session));
  CHECK_FALSE(answer(session, {"msg", "4", "docs: a"}).contains("renumbered"));
  CHECK_FALSE(answer(session, {"undo"}).contains("renumbered"));
  CHECK(answer(session, {"undo"}).value("renumbered", false));
  CHECK(session.saved().plan.commits.size() == 5);
  CHECK(refused(session, {"msg", "4", "docs: a"}) == look);
  REQUIRE(looked(session));
  CHECK(answer(session, {"msg", "4", "docs: a"})["n"] == 4);
}

TEST_CASE("a move between commits that stay counts as a look, and so does its undo") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK_FALSE(answer(session, {"move", ".golangci.yml:12", "--to", "1"}).contains("renumbered"));
  CHECK_FALSE(answer(session, {"undo"}).contains("renumbered"));
  CHECK(answer(session, {"note", "4", "why"})["plan"] == 4);
}

TEST_CASE("show says so when it can't keep which plan it showed") {
  const Folder repo = linter_change();
  Session session = opened(repo.path());
  write_file(repo.path() + "/.git/pickygit/seen.tmp/keep", "");
  CHECK(usage_error(looked(session)).starts_with("cannot write .git/pickygit/seen: "));
}
}
