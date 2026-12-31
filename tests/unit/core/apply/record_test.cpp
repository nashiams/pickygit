#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/apply/record.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"

namespace pickygit {
namespace {
const std::vector<ChangedFile> files{Change("a.cpp").hunk(3, 3, {"-a", "+b"}), Change("b.cpp")};
const SavedPlan saved{.base = std::string(40, 'a'),
                      .tree = std::string(40, 'b'),
                      .version = 3,
                      .plan = placed({0, 1})};
const Applied applied{.tip = std::string(40, 'c'), .index = std::string(40, 'd')};
const std::string start = write_plan_json(files, slots_of(files), saved);
const std::string edit =
    log_line(files, slots_of(files), 3, Edit{Reword{.commit = 0, .title = "feat: a"}});
}

TEST_CASE("a finished apply is one line that reads back as it was written") {
  const std::string line = applied_line({.tip = "1f", .index = "2e"});
  CHECK(line == R"({"who":"user","edit":"apply","tip":"1f","index":"2e"})"
                "\n");
  CHECK(last_applied(line) == Applied{.tip = "1f", .index = "2e"});
  CHECK(last_applied(start + edit + applied_line(applied)) == applied);
  CHECK(last_applied(start + applied_line({.tip = "1f", .index = "2e"}) + applied_line(applied)) ==
        applied);
}

TEST_CASE("only a whole last line counts as a finished apply") {
  const std::string line = applied_line(applied);
  for (const std::string& log :
       {std::string(), std::string("\n"), start, start + edit, start + line + edit,
        start + line.substr(0, line.size() - 1), start + line.substr(0, 40)}) {
    CAPTURE(log);
    CHECK_FALSE(last_applied(log));
  }
  for (const std::string bad :
       {"{", "[]", "7", R"({"edit":"apply"})", R"({"tip":"1f"})", R"({"index":"2e"})",
        R"({"tip":1,"index":"2e"})", R"({"tip":"1f","index":null})"}) {
    CAPTURE(bad);
    CHECK_FALSE(last_applied(start + bad + "\n"));
  }
}

TEST_CASE("the plan before a finished apply, whole or torn, is read as if it weren't there") {
  const std::optional<Log> before = read_log(start + edit, files);
  REQUIRE(before);
  const std::string line = applied_line(applied);
  for (const std::string& rest : {line, line.substr(0, line.size() - 1), line.substr(0, 40)}) {
    CAPTURE(rest);
    const std::optional<Log> log = read_log(start + edit + rest, files);
    REQUIRE(log);
    CHECK(log->good == before->good);
    CHECK(log->history.now == before->history.now);
  }
  CHECK(before->history.now.plan.commits[0].title == "feat: a");
}
}
