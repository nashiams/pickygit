#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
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
  return write_plan_json(files, slots_of(files),
                         SavedPlan{.base = sha1, .tree = sha256, .plan = plan(files)});
}

std::string saved_text(const std::string& commits, const std::string& rest = R"("unplaced":[])"
                                                                             R"(,"left_out":[])") {
  return R"({"schema":2,"base":")" + sha1 + R"(","tree":")" + sha256 +
         R"(","version":1,"commits":)" + commits + "," + rest + "}\n";
}

std::string nested(std::size_t depth) { return std::string(depth, '[') + std::string(depth, ']'); }

const std::vector<ChangedFile> cut_files{
    Change("a-b:1/2.cpp").hunk(3, 3, {"-a", "+b", " same", "+c", "+d", "-e", "+f"}).hunk(20, 21),
    Change("b.cpp").hunk(7, 7, {"+x"}), Change("link").link(true).hunk(1, 1, {"-old", "+new"}),
    added("c.cpp").from("old.cpp").new_mode("")};

Plan cut_plan() {
  const Spot first{.held = Held::commit, .commit = 0};
  const Spot second{.held = Held::commit, .commit = 1};
  const Spot unplaced{.held = Held::unplaced};
  Plan planned = placed({1, 0, 1, 1, 0});
  planned.spots[0] = {second, first, second, second, second, unplaced};
  planned.spots[1] = {Spot{.held = Held::left_out}};
  planned.commits[0] = Commit{.title = "feat: \"x\"",
                              .agent_titled = true,
                              .body = "why\nand how",
                              .note = "ask \xC3\xA9",
                              .comments = {{.text = "all of it"},
                                           {.text = "", .on = Piece{.slot = 0, .lines = {1}}},
                                           {.text = "one", .on = Piece{.slot = 2, .lines = {0}}}},
                              .reviewed = true};
  return planned;
}

const std::string cut_text = saved_text(
    R"([{"hunks":["a-b:1/2.cpp:3/2","c.cpp:0"],"title":"feat: \"x\"","title_by":"agent",)"
    R"("body":"why\nand how",)"
    "\"note\":\"ask \xC3\xA9\","
    R"("comments":[{"text":"all of it"},{"text":"","on":"a-b:1/2.cpp:3/2"},)"
    R"({"text":"one","on":"b.cpp:7/1"}],"reviewed":true},)"
    R"({"hunks":["a-b:1/2.cpp:3/1,3-5","b.cpp:7","link:0"]}])",
    R"("unplaced":["a-b:1/2.cpp:3/6"],"left_out":["a-b:1/2.cpp:20"])");

std::string replaced(std::string text, const std::string& old_text, const std::string& new_text) {
  const std::size_t at = text.find(old_text);
  REQUIRE(at != text.npos);
  REQUIRE(text.find(old_text, at + 1) == text.npos);
  return text.replace(at, old_text.size(), new_text);
}

const std::vector<ChangedFile> one_hunk{Change("a.cpp").hunk(3, 3, {"+a", "+b", "+c"}),
                                        Change("link").link(true).hunk(1, 1, {"-", "+"})};

std::optional<SavedPlan> read_hunks(const std::string& first, const std::string& second) {
  return read_plan_json(saved_text(R"([{"hunks":[)" + first + R"(]},{"hunks":[)" + second + "]}]"),
                        one_hunk);
}
}

TEST_CASE("a plan written and read back is equal, with ids recomputed from the same diff") {
  const std::vector<ChangedFile> files{Change("src/a.cpp").hunk(3, 1).hunk(40, 52),
                                       asset("img/logo.png"),
                                       added("lib/new.cpp").from("lib/old.cpp").new_mode(""),
                                       config("run.sh").new_mode("100755"),
                                       added("src/empty.cpp"),
                                       added("src/b.cpp").hunk(0, 1),
                                       deleted("src/gone.cpp").hunk(1, 0),
                                       asset("img/icon.png")};
  for (const SavedPlan& saved :
       {SavedPlan{.base = sha1, .tree = sha256, .plan = plan(files)},
        SavedPlan{.base = sha256, .tree = sha1, .version = 5000000000, .plan = plan(files)}}) {
    const std::string text = write_plan_json(files, slots_of(files), saved);
    CHECK(read_plan_json(text, files) == saved);
  }
  CHECK(written(files) ==
        saved_text(R"([{"hunks":["src/b.cpp:0"]},{"hunks":["src/empty.cpp:0"]},)"
                   R"({"hunks":["src/a.cpp:3","src/a.cpp:40"]},{"hunks":["src/gone.cpp:1"]},)"
                   R"({"hunks":["img/logo.png:0","img/icon.png:0"]},)"
                   R"({"hunks":["lib/new.cpp:0"]},{"hunks":["run.sh:0"]}])"));
}

TEST_CASE("each kind of file has its exact id") {
  CHECK(written({Change("src/a.cpp").hunk(12, 15)}) ==
        saved_text(R"([{"hunks":["src/a.cpp:12"]}])"));
  CHECK(written({asset("img/logo.png")}) == saved_text(R"([{"hunks":["img/logo.png:0"]}])"));
  CHECK(written({added("lib/new.cpp").from("lib/old.cpp").new_mode("")}) ==
        saved_text(R"([{"hunks":["lib/new.cpp:0"]}])"));
  CHECK(written({Change("run.sh").new_mode("100755")}) ==
        saved_text(R"([{"hunks":["run.sh:0"]}])"));
  CHECK(written({added("src/empty.cpp")}) == saved_text(R"([{"hunks":["src/empty.cpp:0"]}])"));
  CHECK(written({}) == saved_text("[]"));
}

TEST_CASE("parts, titles, notes, comments and marks are written and read back") {
  const SavedPlan saved{.base = sha1, .tree = sha256, .plan = cut_plan()};
  CHECK(write_plan_json(cut_files, slots_of(cut_files), saved) == cut_text);
  CHECK(read_plan_json(cut_text, cut_files) == saved);
}

TEST_CASE("a cut hunk is read back when the hunk before it is longer or shorter") {
  const ChangedFile two = Change("two.cpp").hunk(1, 1, {"+a", "+b"});
  const ChangedFile three = Change("three.cpp").hunk(1, 1, {"+a", "+b", "+c"});
  SavedPlan saved{.base = sha1, .tree = sha256, .plan = placed({1, 0})};
  const Spot first = saved.plan.spots[1][0];
  const Spot second = saved.plan.spots[0][0];
  const std::vector<ChangedFile> longer{three, two};
  saved.plan.spots[1] = {first, second};
  CHECK(read_plan_json(write_plan_json(longer, slots_of(longer), saved), longer) == saved);
  const std::vector<ChangedFile> shorter{two, three};
  saved.plan.spots[1] = {first, second, second};
  CHECK(read_plan_json(write_plan_json(shorter, slots_of(shorter), saved), shorter) == saved);
}

TEST_CASE("parts of one hunk that sit in one place are the whole hunk again") {
  const SavedPlan whole{.base = sha1, .tree = sha256, .plan = placed({0, 1})};
  CHECK(read_hunks(R"("a.cpp:3")", R"("link:0")") == whole);
  CHECK(read_hunks(R"("a.cpp:3/2","a.cpp:3/1,3")", R"("link:0")") == whole);
  CHECK(read_hunks(R"("a.cpp:3/1,2-3")", R"("link:0")") == whole);
  const SavedPlan saved{.base = sha1, .tree = sha256, .plan = cut_plan()};
  CHECK(read_plan_json(replaced(cut_text, R"("b.cpp:7",)", R"("b.cpp:7/1",)"), cut_files) == saved);
}

TEST_CASE("a line in two places, in none, or that isn't there reads as no plan") {
  CHECK(read_hunks(R"("a.cpp:3/1")", R"("a.cpp:3/2-3","link:0")").has_value());
  for (const std::string second :
       {R"("a.cpp:3/1-3","link:0")", R"("a.cpp:3","link:0")", R"("a.cpp:3/3","link:0")",
        R"("a.cpp:3/2-4","link:0")", R"("a.cpp:3/2-3,4","link:0")", R"("a.cpp:3/2,2-3","link:0")",
        R"("a.cpp:3/3,2","link:0")", R"("a.cpp:3/0,2-3","link:0")", R"("a.cpp:3/2-3,3-2","link:0")",
        R"("a.cpp:3/2-3,","link:0")", R"("a.cpp:3/2-","link:0")", R"("a.cpp:3/-3","link:0")",
        R"("a.cpp:3/2-x","link:0")", R"("a.cpp:3/2-3","a.cpp:3/","link:0")",
        R"("a.cpp:3/2-4294967295","link:0")", R"("a.cpp:3/2-3","link:0/1-2")",
        R"("a.cpp:3/2-3","link:0/1","link:0/2")", R"("a.cpp:3/2-3","link")"}) {
    CAPTURE(second);
    CHECK_FALSE(read_hunks(R"("a.cpp:3/1")", second).has_value());
  }
  CHECK_FALSE(read_hunks(R"("a.cpp:3/2")", R"("a.cpp:3/3-2,3","a.cpp:3/1","link:0")").has_value());
  CHECK_FALSE(read_hunks(R"("a.cpp:3/2-3")", R"("a.cpp:3/1,3-2","link:0")").has_value());
}

TEST_CASE("a damaged file reads as no plan") {
  REQUIRE(read_plan_json(cut_text, cut_files).has_value());
  const auto damaged = [](const std::string& old_text, const std::string& new_text) {
    return replaced(cut_text, old_text, new_text);
  };
  const std::vector<std::string> bad{
      std::string{},
      cut_text.substr(0, cut_text.size() - 2),
      std::string{"[]"},
      damaged(R"("schema":2)", R"("schema":"2")"),
      damaged(R"("schema":2)", R"("schema":1)"),
      damaged(R"("schema":2)", R"("schema":3)"),
      damaged(R"("schema":2,)", ""),
      damaged(R"("base":")" + sha1 + "\"", R"("base":5)"),
      damaged(R"("tree":")" + sha256 + "\"", R"("tree":[])"),
      damaged(R"("version":1)", R"("version":-1)"),
      damaged(R"("version":1)", R"("version":"1")"),
      damaged(R"("version":1,)", ""),
      damaged(R"("title":"feat: \"x\"")", R"("title":5)"),
      damaged(R"("body":"why\nand how")", R"("body":[])"),
      damaged("\"note\":\"ask \xC3\xA9\"", R"("note":{})"),
      damaged(R"("reviewed":true)", R"("reviewed":1)"),
      damaged(R"({"text":"all of it"})", R"({"text":5})"),
      damaged(R"({"text":"all of it"})", R"("all of it")"),
      damaged(R"({"text":"all of it"})", "{}"),
      damaged(R"("on":"b.cpp:7/1")", R"("on":5)"),
      damaged(R"("on":"b.cpp:7/1")", R"("on":"b.cpp:7")"),
      damaged(R"("on":"b.cpp:7/1")", R"("on":"b.cpp:7/2")"),
      damaged(R"("on":"b.cpp:7/1")", R"("on":"a-b:1/2.cpp:3/1,2")"),
      damaged(R"("on":"b.cpp:7/1")", R"("on":"d.cpp:7/1")"),
      damaged(R"(,"c.cpp:0"],)", R"(,"c.cpp:0",3],)"),
      damaged(R"(,"c.cpp:0"],)", R"(,"c.cpp:0","c.cpp:0"],)"),
      damaged(R"(,"c.cpp:0"],)", R"(,"c.cpp:0","c.cpp:99"],)"),
      damaged(R"(,"c.cpp:0"],)", "],"),
      damaged(R"(,"link:0"]})", R"(,"link:0"]},{"hunks":[]})"),
      damaged(R"(,"link:0"]})", R"(,"link:0"]},{})"),
      damaged(R"(,"link:0"]})", R"(]},{"hunks":"link:0"})"),
      damaged(R"("unplaced":["a-b:1/2.cpp:3/6"])", R"("unplaced":[])"),
      damaged(R"("unplaced":["a-b:1/2.cpp:3/6"])", R"("unplaced":["a-b:1/2.cpp:3/6","b.cpp:7"])"),
      damaged(R"("left_out":["a-b:1/2.cpp:20"])", R"("left_out":["a-b:1/2.cpp:20","b.cpp:7"])"),
      damaged(R"("left_out":["a-b:1/2.cpp:20"])", R"("left_out":"a-b:1/2.cpp:20")"),
      replaced(saved_text("[]"), R"("unplaced":[],)", ""),
      replaced(saved_text("[]"), R"(,"left_out":[])", ""),
      replaced(saved_text("[]"), R"("commits":[])", R"("commits":{})")};
  for (const std::string& text : bad) {
    CAPTURE(text);
    const bool empty = text.find("hunks") == text.npos;
    CHECK_FALSE(read_plan_json(text, empty ? std::vector<ChangedFile>{} : cut_files).has_value());
  }
}

TEST_CASE("a file nested deep enough to exhaust a recursive reader reads as no plan" *
          doctest::timeout(60) * doctest::test_suite("heavy")) {
  const std::string deep = nested(100000);
  CHECK_FALSE(read_plan_json(saved_text(deep), {}).has_value());
  for (const std::string key : {"hunks", "title", "comments", "reviewed"}) {
    CAPTURE(key);
    CHECK_FALSE(read_plan_json(saved_text(R"([{")" + key + R"(":)" + deep + "}]"), {}).has_value());
  }
  for (const std::string key : {"base", "tree", "version"}) {
    CAPTURE(key);
    CHECK_FALSE(read_plan_json(R"({"schema":2,")" + key + R"(":)" + deep + R"(,"commits":[]})", {})
                    .has_value());
  }
}
}
