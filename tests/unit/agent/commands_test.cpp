#include <doctest/doctest.h>

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "agent/commands.hpp"
#include "app/session.hpp"
#include "asked.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"
#include "fixture.hpp"

namespace pickygit {
namespace {
const std::string workflow = ".github/workflows/test.yml:47";

std::vector<std::string> laid(const Session& session) {
  return laid_out(session.changes().files, session.saved().plan);
}

std::string last_line(const Folder& repo) {
  const std::string log = log_of(repo);
  return log.substr(log.rfind('\n', log.size() - 2) + 1);
}
}

TEST_CASE("only a command with all its words is understood") {
  const std::vector<Asking> wrong{{},
                                  {"show"},
                                  {"show", "x"},
                                  {"show", "-1"},
                                  {"show", ""},
                                  {"show", "1", "2"},
                                  {"move", "a:1"},
                                  {"move", "--to", "1"},
                                  {"move", "a:1", "--to"},
                                  {"move", "a:1", "to", "1"},
                                  {"move", "a:1", "--to", "x"},
                                  {"msg", "1"},
                                  {"msg", "one", "title"},
                                  {"msg", "1", "title", "body", "more"},
                                  {"note", "1"},
                                  {"note", "1", "text", "more"},
                                  {"undo", "1"},
                                  {"redo"},
                                  {"apply", "1"}};
  for (const Asking& words : wrong) {
    CAPTURE(words);
    CHECK_FALSE(command_of(words));
  }
}

TEST_CASE("a commit number outside the plan is refused, and nothing changes") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string log = log_of(repo);
  CHECK(refused(session, {"show", "0"}) == "there is no commit 0, the plan has 5");
  CHECK(refused(session, {"show", "6"}) == "there is no commit 6, the plan has 5");
  CHECK(refused(session, {"move", workflow, "--to", "6"}) ==
        "there is no commit 6, the plan has 5");
  CHECK(refused(session, {"msg", "6", "fix: a"}) == "there is no commit 6, the plan has 5");
  CHECK(refused(session, {"note", "0", "a"}) == "there is no commit 0, the plan has 5");
  CHECK(log_of(repo) == log);
}

TEST_CASE("move puts hunks in a commit and gives the number it has once an empty one is gone") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Json moved = answer(session, {"move", workflow, "doc/yaml_docs.go:153", "--to", "4"});
  CHECK(moved == Json{{"schema", 2},
                      {"plan", 2},
                      {"moved", Json::array({workflow, "doc/yaml_docs.go:153"})},
                      {"to", 3},
                      {"renumbered", true},
                      {"problems", Json::array()},
                      {"warnings", Json::array()}});
  CHECK(laid(session).size() == 3);
  CHECK(laid(session)[2] ==
        "#3 " + workflow +
            " doc/man_docs.go:212 doc/man_docs.go:240 doc/md_docs.go:69 doc/md_docs.go:87"
            " doc/md_docs.go:105 doc/rest_docs.go:82 doc/rest_docs.go:101 doc/rest_docs.go:118"
            " doc/yaml_docs.go:153");
  CHECK(last_line(repo) == R"({"who":"agent","before":1,"after":2,"edit":"move","n":4,"hunks":[")" +
                               workflow + R"(","doc/yaml_docs.go:153"]})" + "\n");
}

TEST_CASE("a hunk spread over commits goes back together when it is moved as a whole") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Plan start = session.saved().plan;
  CHECK(answer(session, {"move", ".golangci.yml:12/3-4", "--to", "1"})["to"] == 1);
  CHECK(session.saved().plan != start);
  const Json whole = answer(session, {"move", ".golangci.yml:12", "--to", "2"});
  CHECK(whole["moved"] == Json::array({".golangci.yml:12"}));
  CHECK(whole["to"] == 2);
  CHECK(session.saved().plan == start);
}

TEST_CASE("moving a hunk to the commit that holds it changes nothing") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string log = log_of(repo);
  const Json moved = answer(session, {"move", workflow, "--to", "1"});
  CHECK(moved["plan"] == 1);
  CHECK(moved["to"] == 1);
  CHECK(log_of(repo) == log);
}

TEST_CASE("one hunk the plan doesn't have stops the whole move, and is named on one line") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string log = log_of(repo);
  for (const std::string gone : {"completions.go:376", "completions.go", "completions.go:375/3",
                                 "completions.go:375/1-3", "completions.go:375/"}) {
    CAPTURE(gone);
    CHECK(refused(session, {"move", workflow, gone, "--to", "3"}) ==
          "the plan has no hunk \"" + gone + "\"");
  }
  CHECK(refused(session, {"move", workflow + "\n" + workflow, "--to", "3"}) ==
        "the plan has no hunk \"" + workflow + "\\n" + workflow + "\"");
  CHECK(log_of(repo) == log);
}

TEST_CASE("a move never empties a commit that a person titled or commented on") {
  const std::string stays = "a person wrote on commit 1, so it keeps its last hunk";
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  person_did(session, Edit{Reword{.commit = 4, .title = "docs: person"}});
  CHECK(refused(session, {"move", "completions.go:375", "doc/yaml_docs.go:153", "--to", "2"}) ==
        "a person wrote on commit 5, so it keeps its last hunk");
  person_did(session, Edit{Reword{.commit = 0, .title = "ci: person"}});
  const std::string titled = log_of(repo);
  CHECK(refused(session, {"move", workflow, "--to", "2"}) == stays);
  CHECK(answer(session, {"move", workflow, "--to", "1"})["to"] == 1);
  CHECK(log_of(repo) == titled);
  person_did(session, Edit{Reword{.commit = 0}});
  person_did(session, Edit{AddComment{.commit = 0, .comment = {.text = "why?"}}});
  CHECK(refused(session, {"move", workflow + "/1-2", "--to", "2"}) == stays);
  CHECK(answer(session, {"move", workflow + "/1", "--to", "2"})["to"] == 2);
  CHECK(refused(session, {"move", workflow + "/2", "--to", "2"}) == stays);
  CHECK(answer(session, {"move", workflow + "/1", "--to", "1"})["to"] == 1);
  CHECK(answer(session, {"move", workflow + "/2", "--to", "2"})["to"] == 2);
  CHECK(session.saved().plan.commits[0].comments.size() == 1);
  CHECK(session.saved().plan.commits[4].title == "docs: person");
}

TEST_CASE("what the agent wrote on a commit goes with its last hunk") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK(answer(session, {"msg", "1", "ci: agent", "why"})["n"] == 1);
  CHECK(answer(session, {"note", "1", "look"})["n"] == 1);
  CHECK(answer(session, {"move", workflow, "--to", "2"})["to"] == 1);
  CHECK(session.saved().plan.commits.size() == 4);
}

TEST_CASE("a step that can't be saved is refused, and the plan stays") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string log = log_of(repo);
  const std::string lock = repo.path() + "/.git/pickygit/plan.lock";
  remove_file(lock);
  write_file(lock + "/keep", "");
  CHECK(
      refused(session, {"note", "2", "why"}).starts_with("cannot write .git/pickygit/plan.lock: "));
  CHECK(log_of(repo) == log);
  CHECK(session.saved().version == 1);
}

TEST_CASE("msg writes the title, and the body only when it is given") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK(answer(session, {"msg", "4", "fix: one", "why"}) == Json{{"schema", 2},
                                                                 {"plan", 2},
                                                                 {"n", 4},
                                                                 {"problems", Json::array()},
                                                                 {"warnings", Json::array()}});
  CHECK(last_line(repo) ==
        R"({"who":"agent","before":1,"after":2,"edit":"reword","n":4,"title":"fix: one",)"
        R"("body":"why"})"
        "\n");
  CHECK(answer(session, {"msg", "4", "fix: two"})["plan"] == 3);
  CHECK(opened(repo.path()).saved() == session.saved());
  const Json kept = answer(session, {"show", "4"});
  CHECK(kept["title"] == "fix: two");
  CHECK(kept["title_by"] == "agent");
  CHECK(kept["body"] == "why");
  CHECK(answer(session, {"msg", "4", "fix: two", ""})["plan"] == 4);
  CHECK(answer(session, {"show", "4"})["body"] == "");
}

TEST_CASE("a title that is empty, blank, of two lines or not utf-8 is refused") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const std::string log = log_of(repo);
  for (const std::string title : {"", " \t", "fix: a\nb", "fix: a\r"}) {
    CAPTURE(title);
    CHECK(refused(session, {"msg", "4", title}) == "a title is one line and not empty");
  }
  CHECK(refused(session, {"msg", "4", "caf\xFF"}) == "the text is not UTF-8: caf\\xFF");
  CHECK(refused(session, {"note", "4", "caf\xFF"}) == "the text is not UTF-8: caf\\xFF");
  CHECK(log_of(repo) == log);
}

TEST_CASE("a title a person wrote stays until the person takes it away") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK(answer(session, {"msg", "4", "fix: agent"})["plan"] == 2);
  person_did(session, Edit{Reword{.commit = 3, .title = "fix: person"}});
  CHECK(refused(session, {"msg", "4", "fix: again"}) ==
        "a person wrote the title of commit 4, so it stays");
  CHECK(answer(session, {"show", "4"})["title"] == "fix: person");
  person_did(session, Edit{Reword{.commit = 3}});
  CHECK(answer(session, {"show", "4"})["title_by"] == "pickygit");
  CHECK(answer(session, {"msg", "4", "fix: again"})["plan"] == 5);
}

TEST_CASE("who wrote a title is still known after a file changed") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK(answer(session, {"msg", "4", "fix: agent"})["plan"] == 2);
  person_did(session, Edit{Reword{.commit = 4, .title = "docs: person"}});
  write_file(repo.path() + "/new.txt", "one\n");
  Session later = opened(repo.path());
  CHECK(later.saved().tree != session.saved().tree);
  CHECK(answer(later, {"show", "4"})["title_by"] == "agent");
  CHECK(answer(later, {"show", "5"})["title_by"] == "user");
}

TEST_CASE("note writes the one note of a commit; a leading ! flags it; no text removes it") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Json before = commits_in(session)[1];
  CHECK_FALSE(before.contains("note"));
  CHECK(answer(session, {"note", "2", "! breaks the old linter"}) ==
        Json{{"schema", 2},
             {"plan", 2},
             {"n", 2},
             {"problems", Json::array()},
             {"warnings", Json::array()}});
  const Json flagged = commits_in(session)[1];
  CHECK(flagged["note"] == "! breaks the old linter");
  CHECK(flagged["flag"] == true);
  CHECK(answer(session, {"note", "2", "only settings!"})["plan"] == 3);
  const Json plain = commits_in(session)[1];
  CHECK(plain["note"] == "only settings!");
  CHECK_FALSE(plain.contains("flag"));
  CHECK(answer(session, {"note", "2", ""})["plan"] == 4);
  CHECK(commits_in(session)[1] == before);
}

TEST_CASE("undo takes back the agent's steps, last first, and says which") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  const Plan start = session.saved().plan;
  CHECK(refused(session, {"undo"}) == "there is nothing to undo");
  CHECK(answer(session, {"note", "2", "why"})["plan"] == 2);
  CHECK(answer(session, {"move", workflow, "--to", "3"})["plan"] == 3);
  REQUIRE(looked(session));
  CHECK(answer(session, {"undo"}) ==
        Json{{"schema", 2},
             {"plan", 4},
             {"undone", {{"edit", "move"}, {"n", 3}, {"hunks", Json::array({workflow})}}},
             {"renumbered", true},
             {"problems", Json::array()},
             {"warnings", Json::array()}});
  REQUIRE(looked(session));
  CHECK(answer(session, {"undo"})["undone"] == Json{{"edit", "note"}, {"n", 2}, {"note", "why"}});
  CHECK(session.saved().plan == start);
  CHECK(refused(session, {"undo"}) == "there is nothing to undo");
}

TEST_CASE("undo never takes back or goes past what a person did") {
  const std::string stays = "a person made the last step, so it stays";
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  person_did(session, Edit{MarkReviewed{.commit = 0, .reviewed = true}});
  CHECK(refused(session, {"undo"}) == stays);
  CHECK(answer(session, {"note", "2", "one"})["plan"] == 3);
  CHECK(answer(session, {"note", "2", "two"})["plan"] == 4);
  person_did(session, Undo{});
  CHECK(refused(session, {"undo"}) == stays);
  CHECK(answer(session, {"note", "3", "three"})["plan"] == 6);
  CHECK(answer(session, {"undo"})["undone"]["note"] == "three");
  CHECK(answer(session, {"undo"})["undone"]["note"] == "one");
  CHECK(refused(session, {"undo"}) == stays);
  CHECK(session.saved().plan.commits[0].reviewed);
}

TEST_CASE("undo follows what a person took back and put back again") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK(answer(session, {"note", "2", "one"})["plan"] == 2);
  person_did(session, Undo{});
  person_did(session, Redo{});
  CHECK(answer(session, {"note", "3", "two"})["plan"] == 5);
  CHECK(answer(session, {"undo"})["undone"]["note"] == "two");
  CHECK(answer(session, {"undo"})["undone"]["note"] == "one");
  CHECK(refused(session, {"undo"}) == "there is nothing to undo");
}

TEST_CASE("undo has nothing to take back once every change is gone") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK(answer(session, {"note", "2", "why"})["plan"] == 2);
  CHECK(run_git(repo.path(), {"reset", "-q", "--hard"}).status == 0);
  Session clean = agent_in(repo);
  CHECK(refused(clean, {"undo"}) == "there is nothing to undo");
}

TEST_CASE("a step the person takes while a command runs is kept, and the command can go again") {
  const Folder repo = linter_change();
  Session agent = agent_in(repo);
  Session screen = opened(repo.path());
  took(screen, Edit{SetNote{.commit = 1, .note = "first"}});
  const std::string log = log_of(repo);
  CHECK(refused(agent, {"note", "3", "second"}) ==
        "the plan changed in another pickygit; try again");
  CHECK(log_of(repo) == log);
  REQUIRE(looked(agent));
  CHECK(answer(agent, {"note", "3", "second"})["plan"] == 3);
  CHECK(commits_in(agent)[1]["note"] == "first");
  CHECK(commits_in(agent)[2]["note"] == "second");
}
}
