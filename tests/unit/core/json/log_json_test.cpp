#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"

namespace pickygit {
namespace {
const std::vector<ChangedFile> files{
    Change("a.cpp").hunk(3, 3, {"-a", "+b", "+c"}).hunk(20, 21, {"+d"}),
    Change("b.cpp").hunk(7, 7, {"+x"}), Change("c.png").binary(true)};
const std::vector<Slot> slots = slots_of(files);
const SavedPlan saved{.base = std::string(40, 'a'),
                      .tree = std::string(40, 'b'),
                      .version = 3,
                      .plan = placed({0, 0, 1, 1})};

std::string line(const Step& step) {
  const std::string text = log_line(files, slots_of(files), 3, step);
  const std::string head = R"({"who":"user","before":3,"after":4,)";
  CHECK(text.starts_with(head));
  CHECK(text.ends_with("}\n"));
  return text.substr(head.size(), text.size() - head.size() - 2);
}

const std::vector<Step> steps{
    Edit{Move{.pieces = named(files, {"a.cpp:3/2"}), .to = in(1)}},
    Edit{Move{.pieces = named(files, {"c.png:0", "a.cpp:20"}), .to = unplaced}},
    Edit{MoveToNew{.pieces = named(files, {"c.png:0"}), .below = 2}},
    Edit{Reword{.commit = 2, .title = "feat: c", .body = "why"}},
    Undo{},
    Undo{},
    Redo{},
    Edit{Swap{.lower = 0}},
    Edit{Move{.pieces = named(files, {"a.cpp:3/1,3"}), .to = left_out}},
    Edit{SetNote{.commit = 1, .note = "ask"}},
    Edit{
        AddComment{.commit = 0, .comment = {.text = "this", .on = named(files, {"b.cpp:7/1"})[0]}}},
    Edit{MarkReviewed{.commit = 0, .reviewed = true}},
    Edit{MoveToNew{.pieces = named(files, {"a.cpp:20"}), .below = 0}},
    Edit{Squash{.commit = 1}},
    Edit{Squash{.commit = 1, .keep_lower = true}},
    Undo{}};

struct Written {
  std::string text;
  EditHistory history;
};

Written written(const std::vector<Step>& taken) {
  Written log{.text = write_plan_json(files, slots_of(files), saved),
              .history = EditHistory{.now = saved, .start = saved.plan, .done = {}, .undone = {}}};
  for (const Step& step : taken) {
    const std::uint64_t before = log.history.now.version;
    REQUIRE(take_step(slots, log.history, step));
    log.text += log_line(files, slots_of(files), before, step);
  }
  return log;
}

std::optional<Plan> read_plan(const std::string& text) {
  return read_log(text, files).transform([](const Log& log) { return log.history.now.plan; });
}
}

TEST_CASE("each edit, undo and redo is one line: who, versions, and what") {
  CHECK(line(steps[0]) == R"("edit":"move","n":2,"hunks":["a.cpp:3/2"])");
  CHECK(line(steps[1]) == R"("edit":"unplace","hunks":["c.png:0","a.cpp:20"])");
  CHECK(line(steps[2]) == R"("edit":"move_to_new","n":3,"hunks":["c.png:0"])");
  CHECK(line(steps[3]) == R"("edit":"reword","n":3,"title":"feat: c","body":"why")");
  CHECK(line(Edit{Reword{.commit = 0}}) == R"("edit":"reword","n":1)");
  CHECK(line(steps[4]) == R"("edit":"undo")");
  CHECK(line(steps[6]) == R"("edit":"redo")");
  CHECK(line(steps[7]) == R"("edit":"swap","n":1)");
  CHECK(line(steps[8]) == R"("edit":"leave_out","hunks":["a.cpp:3/1,3"])");
  CHECK(line(steps[9]) == R"("edit":"note","n":2,"note":"ask")");
  CHECK(line(steps[10]) ==
        R"("edit":"comment","n":1,"comments":[{"text":"this","on":"b.cpp:7/1"}])");
  CHECK(line(steps[11]) == R"("edit":"review","n":1,"reviewed":true)");
  CHECK(line(Edit{MarkReviewed{.commit = 1}}) == R"("edit":"review","n":2)");
  CHECK(line(steps[13]) == R"("edit":"squash","n":2)");
  CHECK(line(steps[14]) == R"("edit":"fixup","n":2)");
}

TEST_CASE("the log keeps who made a step, and with it whose title it is") {
  CHECK(log_line(files, slots, 3, Undo{}, true) ==
        R"({"who":"agent","before":3,"after":4,"edit":"undo"})"
        "\n");
  for (const bool agent : {true, false}) {
    const Edit reword = Reword{.commit = 0, .title = "fix: a", .agent = agent};
    const std::string text =
        write_plan_json(files, slots, saved) + log_line(files, slots, saved.version, reword, agent);
    CHECK(text.ends_with(R"("edit":"reword","n":1,"title":"fix: a"})"
                         "\n"));
    CHECK(read_plan(text) == edited(slots, saved.plan, reword));
  }
}

TEST_CASE("the log replays to the plan, its version, and what can be undone or redone") {
  const Written log = written(steps);
  const std::optional<Log> read = read_log(log.text, files);
  REQUIRE(read);
  CHECK(read->good == log.text.size());
  CHECK(read->history.now == log.history.now);
  CHECK(read->history.now.version == saved.version + steps.size());
  EditHistory again = read->history;
  EditHistory taken = log.history;
  for (const Step& step : {Step{Redo{}}, Step{Undo{}}, Step{Undo{}}, Step{Redo{}}}) {
    CHECK(take_step(slots, again, step) == take_step(slots, taken, step));
    CHECK(again.now == taken.now);
  }
  CHECK(log_start(log.text) ==
        SavedPlan{.base = saved.base, .tree = saved.tree, .version = saved.version});
  const Written fixed = written({Edit{Reword{.commit = 0, .title = "feat: a", .body = "why a"}},
                                 Edit{Reword{.commit = 1, .title = "fix: b", .body = "why b"}},
                                 Edit{Squash{.commit = 1, .keep_lower = true}}});
  CHECK(read_plan(fixed.text) == fixed.history.now.plan);
}

TEST_CASE("a torn last line is not read, and the lines before it stand") {
  const Written log = written({steps[0], steps[1]});
  const std::string next = log_line(files, slots_of(files), 5, steps[3]);
  for (const std::string& torn : {next.substr(0, next.size() - 1), next.substr(0, 9)}) {
    CAPTURE(torn);
    const std::optional<Log> read = read_log(log.text + torn, files);
    REQUIRE(read);
    CHECK(read->good == log.text.size());
    CHECK(read->history.now == log.history.now);
  }
}

TEST_CASE("a bad line means damage: the edits before it stand and the rest is dropped") {
  const Written two = written({steps[0], steps[1]});
  const Written three = written({steps[0], steps[1], steps[2]});
  const std::string last = three.text.substr(two.text.size());
  const Written one = written({steps[0]});
  for (const std::string bad : {"{\n", "[]\n",
                                R"({"edit":"jump"})"
                                "\n",
                                R"({"edit":"move","n":1,"hunks":["z.cpp:1"]})"
                                "\n",
                                R"({"edit":"move","n":1,"hunks":"a.cpp:20"})"
                                "\n",
                                R"({"edit":"move_to_new","n":1})"
                                "\n",
                                R"({"edit":"comment","n":1})"
                                "\n",
                                R"({"edit":"comment","n":1,"comments":[{"text":"a"},{"text":"b"}]})"
                                "\n",
                                R"({"edit":"reword","n":1,"title":7})"
                                "\n",
                                R"({"hunks":["b.cpp:7"]})"
                                "\n",
                                R"({"edit":"redo"})"
                                "\n"}) {
    CAPTURE(bad);
    const std::optional<Log> read = read_log(two.text + bad + last, files);
    REQUIRE(read);
    CHECK(read->good == two.text.size());
    CHECK(read->history.now == two.history.now);
  }
  CHECK(read_plan(one.text +
                  R"({"edit":"undo"})"
                  "\n" +
                  R"({"edit":"undo"})"
                  "\n") == saved.plan);
}

TEST_CASE("a number that is missing, zero or past the top names no commit") {
  const Written base = written({});
  for (const std::string n : {"", R"("n":0,)", R"("n":-1,)", R"("n":"1",)", R"("n":3,)"}) {
    CAPTURE(n);
    CHECK(read_plan(base.text + R"({"edit":"move",)" + n + R"("hunks":["b.cpp:7"]})" + "\n") ==
          saved.plan);
  }
  CHECK(read_plan(base.text + R"({"edit":"move","n":1,"hunks":["b.cpp:7"]})" + "\n") ==
        edited(slots, saved.plan, Move{.pieces = named(files, {"b.cpp:7"}), .to = in(0)}));
}

TEST_CASE("a log with no start plan, or a start that can't be read, is no log") {
  CHECK_FALSE(read_log("", files));
  CHECK_FALSE(read_log(write_plan_json(files, slots_of(files), saved).substr(1), files));
  const std::string start = write_plan_json(files, slots_of(files), saved);
  CHECK_FALSE(read_log(start.substr(0, start.size() - 1), files));
  CHECK_FALSE(log_start(""));
  CHECK_FALSE(log_start(R"({"base":"a"})"));
  CHECK_FALSE(log_start(R"({"base":1,"tree":"b","version":7})"));
  CHECK_FALSE(log_start(R"({"base":"a","tree":1,"version":7})"));
  CHECK_FALSE(log_start(R"({"base":"a","tree":"b"})"));
  CHECK(log_start(R"({"base":"a","tree":"b","version":7})"
                  "\nrest") == SavedPlan{.base = "a", .tree = "b", .version = 7});
}
}
