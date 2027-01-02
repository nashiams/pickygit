#include <doctest/doctest.h>

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "agent/commands.hpp"
#include "app/session.hpp"
#include "asked.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"
#include "fixture.hpp"

namespace pickygit {
namespace {
const std::string workflow = ".github/workflows/test.yml:47";

std::vector<std::string> laid(const Session& session) {
  return laid_out(session.changes().files, session.saved().plan);
}
}

TEST_CASE("only a move goes to new") {
  CHECK(command_of(Asking{"move", "a:1", "--to", "new"}));
  const std::vector<Asking> wrong{{"move", "a:1", "--to", "New"},
                                  {"move", "a:1", "--to", ""},
                                  {"show", "new"},
                                  {"msg", "new", "fix: a"},
                                  {"note", "new", "why"}};
  for (const Asking& words : wrong) {
    CAPTURE(words);
    CHECK_FALSE(command_of(words));
  }
}

TEST_CASE("move to new puts a commit right below the one the hunk came from") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Plan start = session.saved().plan;
  const Json hunks = Json::array({".golangci.yml:12/3-4"});
  CHECK(answer(session, {"move", ".golangci.yml:12/3-4", "--to", "new"}) ==
        Json{{"schema", 2},
             {"plan", 2},
             {"moved", hunks},
             {"to", 2},
             {"renumbered", true},
             {"problems", Json::array()},
             {"warnings", Json::array()}});
  CHECK(laid(session).size() == 6);
  CHECK(laid(session)[0] == "#1 " + workflow);
  CHECK(laid(session)[1] == "#2 .golangci.yml:12/3-4");
  CHECK(laid(session)[2] == "#3 .golangci.yml:12/1-2,5-12 .golangci.yml:30");
  CHECK(answer(session, {"show", "2"})["title_by"] == "pickygit");
  CHECK(refused(session, {"undo"}) == look);
  REQUIRE(looked(session));
  const Json undone = answer(session, {"undo"});
  CHECK(undone["undone"] == Json{{"edit", "move_to_new"}, {"n", 2}, {"hunks", hunks}});
  CHECK(undone.value("renumbered", false));
  CHECK(session.saved().plan == start);
  CHECK(refused(session, {"note", "2", "why"}) == look);
}

TEST_CASE("a new commit that takes the place of an emptied one still shifts the numbers") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Plan start = session.saved().plan;
  const Json moved = answer(session, {"move", "completions.go:375", workflow, "--to", "new"});
  CHECK(moved["to"] == 2);
  CHECK(moved.value("renumbered", false));
  CHECK(laid(session).size() == 5);
  CHECK(laid(session)[0] == "#1 .golangci.yml:12 .golangci.yml:30");
  CHECK(laid(session)[1] == "#2 " + workflow + " completions.go:375");
  CHECK(refused(session, {"msg", "2", "fix: a"}) == look);
  REQUIRE(looked(session));
  CHECK(answer(session, {"undo"}).value("renumbered", false));
  CHECK(session.saved().plan == start);
  CHECK(refused(session, {"msg", "2", "fix: a"}) == look);
}

TEST_CASE("hunks of several commits go below the commit of the first one named") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string code = "completions.go:375";
  const std::string docs = "doc/yaml_docs.go:153";
  CHECK(answer(session, {"move", code, docs, "--to", "new"})["to"] == 3);
  CHECK(laid(session).size() == 5);
  CHECK(laid(session)[2] == "#3 " + code + " " + docs);
  REQUIRE(looked(session));
  CHECK(answer(session, {"undo"})["plan"] == 3);
  REQUIRE(looked(session));
  CHECK(answer(session, {"move", docs, code, "--to", "new"})["to"] == 5);
  CHECK(laid(session)[4] == "#5 " + code + " " + docs);
}

TEST_CASE("a hunk that is in no commit gets a new one on top") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  person_did(session,
             Edit{Move{.pieces = named(session.changes().files, {workflow}), .to = unplaced}});
  CHECK(session.saved().plan.commits.size() == 4);
  CHECK(answer(session, {"move", workflow, "--to", "new"})["to"] == 5);
  CHECK(laid(session).back() == "#5 " + workflow);
}

TEST_CASE("a whole commit moved to new stays as it is, unless a person wrote on it") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Json same = answer(session, {"move", workflow, "--to", "new"});
  CHECK(same["plan"] == 1);
  CHECK(same["to"] == 1);
  CHECK_FALSE(same.contains("renumbered"));
  CHECK_FALSE(answer(session, {"note", "2", "why"}).contains("renumbered"));
  person_did(session, Edit{Reword{.commit = 0, .title = "ci: person"}});
  CHECK(refused(session, {"move", workflow, "--to", "new"}) ==
        "a person wrote on commit 1, so it keeps its last hunk");
  CHECK(answer(session, {"move", workflow + "/1", "--to", "new"})["to"] == 1);
  CHECK(session.saved().plan.commits[1].title == "ci: person");
}
}
