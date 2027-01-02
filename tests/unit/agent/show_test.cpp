#include <doctest/doctest.h>

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "asked.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"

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

TEST_CASE("show N gives the body and the person's comments with their lines") {
  const Folder repo = linter_change();
  Session session = agent_in(repo);
  person_did(session, Edit{Reword{.commit = 2, .title = "fix: mine", .body = "why"}});
  person_did(session, Edit{AddComment{.commit = 2, .comment = {.text = "all of it"}}});
  const std::vector<Piece> line = named(session.changes().files, {"completions.go:375/2"});
  person_did(session, Edit{AddComment{.commit = 2, .comment = {.text = "this", .on = line[0]}}});
  const Json shown = answer(session, {"show", "3"});
  CHECK(shown["title"] == "fix: mine");
  CHECK(shown["title_by"] == "user");
  CHECK_FALSE(shown.contains("draft"));
  CHECK(shown["body"] == "why");
  CHECK(shown["comments"] ==
        Json::parse(R"([{"text":"all of it"},{"text":"this","on":"completions.go:375/2"}])"));
}
}
