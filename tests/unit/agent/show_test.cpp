#include <doctest/doctest.h>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "asked.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"
#include "fixture.hpp"

namespace pickygit {
TEST_CASE("show N gives the plan's entry with the title's author and each hunk's changed lines") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  Json expected = commits_in(session)[4];
  expected.update(Json::parse(R"({"schema":2,"plan":1,"title_by":"pickygit","body":"","comments":[],
    "problems":[],"hunks":[{"id":"doc/yaml_docs.go:153","removed":1,"added":1,
    "text":"-\t\tif !(len(flag.ShorthandDeprecated) > 0) && len(flag.Shorthand) > 0 {\n+\t\tif len(flag.ShorthandDeprecated) == 0 && len(flag.Shorthand) > 0 {"}]})"));
  CHECK(expected["n"] == 5);
  CHECK(answer(session, {"show", "5"}) == expected);
}

TEST_CASE("show N gives only the lines of a hunk that the commit holds") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  CHECK(answer(session, {"move", ".golangci.yml:12/3-4", "--to", "1"})["to"] == 1);
  const Json first = answer(session, {"show", "1"})["hunks"];
  REQUIRE(first.size() == 2);
  CHECK(first[0]["id"] == ".github/workflows/test.yml:47");
  CHECK(first[1] == Json::parse(R"({"id":".golangci.yml:12/3-4","removed":1,"added":1,
    "text":"-  deadline: 5m\n+  timeout: 5m"})"));
  const Json rest = answer(session, {"show", "2"})["hunks"][0];
  CHECK(rest["id"] == ".golangci.yml:12/1-2,5-12");
  CHECK(rest["removed"] == 2);
  CHECK(rest["added"] == 8);
  CHECK(rest["text"].get<std::string>().starts_with("+version: \"2\"\n+\n+\n+formatters:\n"));
}

TEST_CASE("show N gives the body, the note and the person's comments with their lines") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  person_did(session, Edit{Reword{.commit = 2, .title = "fix: mine", .body = "why"}});
  person_did(session, Edit{AddComment{.commit = 2, .comment = {.text = "all of it"}}});
  const std::vector<Piece> line = named(session.changes().files, {"completions.go:375/2"});
  person_did(session, Edit{AddComment{.commit = 2, .comment = {.text = "this", .on = line[0]}}});
  CHECK(answer(session, {"note", "3", "! only style"})["n"] == 3);
  const Json shown = answer(session, {"show", "3"});
  CHECK(shown["title"] == "fix: mine");
  CHECK(shown["title_by"] == "user");
  CHECK_FALSE(shown.contains("draft"));
  CHECK(shown["body"] == "why");
  CHECK(shown["note"] == "! only style");
  CHECK(shown["flag"] == true);
  CHECK(shown["comments"] ==
        Json::parse(R"([{"text":"all of it"},{"text":"this","on":"completions.go:375/2"}])"));
}

TEST_CASE("show N leaves out a problem that belongs to no commit") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  person_did(session, Edit{Move{.pieces = {Piece{.slot = 0}}, .to = Spot{.held = Held::unplaced}}});
  CHECK(answer(session, {"note", "1", "look"})["problems"] ==
        Json::parse(R"([{"kind":"unplaced","hunk":".github/workflows/test.yml:47"}])"));
  CHECK(answer(session, {"show", "1"})["problems"] == Json::array());
}

TEST_CASE("show N lists a whole file as one hunk, and a binary file without text") {
  const Folder repo = linter_change();
  write_file(repo.path() + "/new.txt", "one\ntwo\n");
  write_file(repo.path() + "/new.bin", std::string("a\0b", 3));
  Session session = agent_in(repo);
  const Json moved = answer(session, {"move", "new.txt:0", "new.bin:0", "--to", "1"});
  const auto hunks = answer(session, {"show", std::to_string(moved["to"].get<int>())})["hunks"]
                         .get<std::vector<Json>>();
  CHECK(std::ranges::contains(
      hunks, Json::parse(R"({"id":"new.txt:0","removed":0,"added":2,"text":"+one\n+two"})")));
  CHECK(std::ranges::contains(
      hunks, Json::parse(R"({"id":"new.bin:0","removed":0,"added":0,"text":""})")));
}
}
