#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
const std::string sha1(40, 'a');
const std::string sha256(64, 'b');

std::string written(const std::vector<ChangedFile>& files) {
  return write_plan_json(files, SavedPlan{.base = sha1, .tree = sha256, .plan = plan(files)});
}

std::string saved_text(const std::string& commits) {
  return R"({"schema":1,"base":")" + sha1 + R"(","tree":")" + sha256 + R"(","commits":)" + commits +
         "}\n";
}

std::string nested(std::size_t depth) { return std::string(depth, '[') + std::string(depth, ']'); }

const std::vector<ChangedFile> read_files{
    Change("a.cpp").hunk(3, 5).hunk(9, 14), Change("b.cpp").hunk(7, 2),
    Change("c.cpp").from("old.cpp").old_mode("").new_mode("")};
}

TEST_CASE("a plan written and read back is equal, with ids recomputed from the same diff") {
  const std::vector<ChangedFile> files{
      Change("src/a.cpp").hunk(3, 1).hunk(40, 52),
      Change("img/logo.png").code(false).binary(true),
      Change("lib/new.cpp").from("lib/old.cpp").old_mode("").new_mode(""),
      Change("run.sh").code(false).new_mode("100755"),
      Change("src/empty.cpp").old_mode(""),
      Change("src/b.cpp").old_mode("").hunk(0, 1),
      Change("src/gone.cpp").new_mode("").hunk(1, 0),
      Change("img/icon.png").code(false).binary(true)};
  for (const SavedPlan& saved : {SavedPlan{.base = sha1, .tree = sha256, .plan = plan(files)},
                                 SavedPlan{.base = sha256, .tree = sha1, .plan = plan(files)}}) {
    const std::string text = write_plan_json(files, saved);
    CHECK(read_plan_json(text, files) == saved);
  }
  CHECK(written(files) ==
        saved_text(R"([{"hunks":["img/icon.png:0","img/logo.png:0"],"kind":"mechanical"},)"
                   R"({"hunks":["run.sh:0"]},{"hunks":["src/b.cpp:0"]},)"
                   R"({"hunks":["src/empty.cpp:0"]},{"hunks":["src/a.cpp:3","src/a.cpp:40"]},)"
                   R"({"hunks":["src/gone.cpp:1"]},{"hunks":["lib/new.cpp:0"]}])"));
}

TEST_CASE("each kind of file has its exact id") {
  CHECK(written({Change("src/a.cpp").hunk(12, 15)}) ==
        saved_text(R"([{"hunks":["src/a.cpp:12"]}])"));
  CHECK(written({Change("img/logo.png").code(false).binary(true)}) ==
        saved_text(R"([{"hunks":["img/logo.png:0"],"kind":"mechanical"}])"));
  CHECK(written({Change("lib/new.cpp").from("lib/old.cpp").old_mode("").new_mode("")}) ==
        saved_text(R"([{"hunks":["lib/new.cpp:0"]}])"));
  CHECK(written({Change("run.sh").new_mode("100755")}) ==
        saved_text(R"([{"hunks":["run.sh:0"]}])"));
  CHECK(written({Change("src/empty.cpp").old_mode("")}) ==
        saved_text(R"([{"hunks":["src/empty.cpp:0"]}])"));
  CHECK(written({}) == saved_text("[]"));
}

TEST_CASE("reading keeps the commits as saved, down to each hunk") {
  CHECK(read_plan_json(R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["b.cpp:7"]},)"
                       R"({"hunks":["c.cpp:0","a.cpp:9","a.cpp:3"],"kind":"mechanical"}]})",
                       read_files) ==
        SavedPlan{.base = "x",
                  .tree = "y",
                  .plan = Plan{.commits = {{.files = {1}}, {.files = {2, 0}, .mechanical = true}},
                               .hunk_commit = {1, 1, 0}}});
}

TEST_CASE("a bad file reads as no plan") {
  const std::string commits =
      R"([{"hunks":["a.cpp:3","a.cpp:9"]},{"hunks":["b.cpp:7","c.cpp:0"]}])";
  const std::string good = R"({"schema":1,"base":"x","tree":"y","commits":)" + commits + "}";
  CHECK(read_plan_json(good, read_files).has_value());
  const std::vector<std::string> bad{
      std::string{},
      good.substr(0, good.size() - 1),
      std::string{"[]"},
      R"({"schema":"1","base":"x","tree":"y","commits":)" + commits + "}",
      R"({"schema":2,"base":"x","tree":"y","commits":)" + commits + "}",
      R"({"base":"x","tree":"y","commits":)" + commits + "}",
      R"({"schema":1,"base":5,"tree":"y","commits":)" + commits + "}",
      R"({"schema":1,"base":"x","tree":[],"commits":)" + commits + "}",
      R"({"schema":1,"base":"x","tree":"y","commits":{"a":{"hunks":["a.cpp:3","a.cpp:9",)"
      R"("b.cpp:7","c.cpp:0"]}}})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9",)"
      R"("b.cpp:7"]},{"hunks":"c.cpp:0"}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9"]},)"
      R"({"hunks":["b.cpp:7","c.cpp:0"],"kind":"other"}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9"]},)"
      R"({"hunks":["b.cpp:7","c.cpp:0"],"kind":5}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9",3]},)"
      R"({"hunks":["b.cpp:7","c.cpp:0"]}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9"]},)"
      R"({"hunks":["b.cpp:7","c.cpp:0","a.cpp:99"]}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9"]},)"
      R"({"hunks":["b.cpp:7","c.cpp:0","a.cpp:3"]}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9"]},)"
      R"({"hunks":["b.cpp:7"]}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","b.cpp:7"]},)"
      R"({"hunks":["c.cpp:0","a.cpp:9"],"kind":"mechanical"}]})",
      R"({"schema":1,"base":"x","tree":"y","commits":[{"hunks":["a.cpp:3","a.cpp:9"]},)"
      R"({"hunks":[]},{"hunks":["b.cpp:7","c.cpp:0"]}]})"};
  for (const std::string& text : bad) {
    CAPTURE(text);
    CHECK_FALSE(read_plan_json(text, read_files).has_value());
  }
}

TEST_CASE("a file nested deep enough to exhaust a recursive reader reads as no plan") {
  const std::string head = R"({"schema":1,"base":"x","tree":"y","commits":)";
  CHECK_FALSE(read_plan_json(head + nested(100000) + "}", read_files).has_value());
  CHECK_FALSE(
      read_plan_json(head + R"([{"hunks":)" + nested(100000) + "}]}", read_files).has_value());
  CHECK_FALSE(read_plan_json(head + R"([{"hunks":["a.cpp:3","a.cpp:9","b.cpp:7","c.cpp:0"],)" +
                                 R"("kind":)" + nested(100000) + "}]}",
                             read_files)
                  .has_value());
  CHECK_FALSE(
      read_plan_json(R"({"schema":1,"base":)" + nested(100000) + R"(,"tree":"y","commits":[]})",
                     read_files)
          .has_value());
  CHECK_FALSE(
      read_plan_json(R"({"schema":1,"base":"x","tree":)" + nested(100000) + R"(,"commits":[]})",
                     read_files)
          .has_value());
}
}
