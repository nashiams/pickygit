#include <doctest/doctest.h>

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"

namespace pickygit {
namespace {
constexpr Spot unplaced{.held = Held::unplaced};
constexpr Spot left_out{.held = Held::left_out};

Spot in(std::uint32_t commit) { return Spot{.held = Held::commit, .commit = commit}; }

std::vector<Change> random_change(std::mt19937& random) {
  const auto below = [&random](std::uint32_t limit) {
    return static_cast<std::uint32_t>(random() % limit);
  };
  const std::uint32_t size = 2 + below(9);
  std::vector<std::string> paths;
  for (std::uint32_t at = 0; at < size; ++at) {
    const std::string folder = std::vector<std::string>{"a/", "b/", "db/migrations/"}[below(3)];
    paths.push_back(folder + std::to_string(at) + (below(4) == 0 ? "_test.go" : ".go"));
  }
  std::vector<Change> files;
  for (const std::string& path : paths) {
    Change change(path);
    const std::uint32_t kind = below(6);
    if (kind == 0) {
      change.old_mode("");
    } else if (kind == 1) {
      change.new_mode("");
    }
    if (below(7) == 0) {
      files.push_back(change.code(false).binary(true));
      continue;
    }
    for (std::uint32_t edge = below(4); edge > 0; --edge) {
      if (kind != 1) {
        change.uses({paths[below(size)]});
      }
      if (kind != 0) {
        change.used({paths[below(size)]});
      }
    }
    files.push_back(change);
  }
  return files;
}

std::vector<Change> loop_of(std::uint32_t files, const std::string& first) {
  const auto name = [&](std::uint32_t at) { return at == 0 ? first : "f" + std::to_string(at); };
  std::vector<Change> loop;
  for (const std::uint32_t at : plan_detail::indexes(files)) {
    loop.push_back(Change(name(at)).uses({name((at + 1) % files)}));
  }
  return loop;
}

Problems in_loop(std::uint32_t files, const std::string& first) {
  std::vector<Change> loop = loop_of(files, first);
  loop[0].uses({"made"});
  loop.push_back(Change("user").uses({"made"}));
  loop.push_back(added("made"));
  return problems_of(loop, placed(plan_detail::index_list(files + 2)));
}
}

TEST_CASE("a plan from the rules has no problem") {
  std::mt19937 random(1);
  for (std::uint32_t round = 0; round < 3000; ++round) {
    const std::vector<Change> files = random_change(random);
    CAPTURE(round);
    REQUIRE(problems_of(files, plan(files)) == Problems{});
  }
}

TEST_CASE("a commit before what it imports is one problem, naming the highest commit it needs") {
  const std::vector<Change> files{Change("a.cpp").uses({"b.cpp", "c.cpp"}),
                                  Change("a2.cpp").uses({"b.cpp"}), Change("b.cpp"),
                                  Change("c.cpp").uses({"b.cpp"}), Change("d.cpp")};
  CHECK(problems_of(files, placed({2, 2, 0, 1, 3})) == Problems{});
  CHECK(problems_of(files, placed({0, 0, 1, 2, 3})) == Problems{.order = {{.n = 1, .needs = 3}}});
  CHECK(problems_of(files, placed({1, 1, 3, 0, 2})) ==
        Problems{.order = {{.n = 1, .needs = 4}, {.n = 2, .needs = 4}}});
  CHECK(problems_of(files, placed({0, 0, 0, 0, 0})) == Problems{});
}

TEST_CASE("a file that needs several files needs all of them") {
  const std::vector<Change> files{Change("main.cpp").uses({"a/x.hpp", "b/x.hpp"}),
                                  Change("a/x.hpp"), Change("b/x.hpp")};
  CHECK(problems_of(files, placed({2, 0, 1})) == Problems{});
  CHECK(problems_of(files, placed({1, 0, 2})) == Problems{.order = {{.n = 2, .needs = 3}}});
  CHECK(problems_of(files, placed({1, 2, 0})) == Problems{.order = {{.n = 2, .needs = 3}}});
}

TEST_CASE("a split file is out of order only when all of it comes before all of the other") {
  const std::vector<Change> files{Change("a.cpp").uses({"b.cpp"}).hunk(1, 1).hunk(9, 9),
                                  Change("b.cpp").hunk(1, 1).hunk(9, 9)};
  CHECK(problems_of(files, placed({0, 2, 1, 1})) == Problems{});
  CHECK(problems_of(files, placed({1, 1, 0, 2})) == Problems{});
  CHECK(problems_of(files, placed({0, 1, 2, 3})) == Problems{.order = {{.n = 2, .needs = 3}}});
}

TEST_CASE("commits that import each other in a ring need each other, whatever lies between them") {
  const std::vector<Change> pair{Change("a.ts").uses({"b.ts"}), Change("b.ts").uses({"a.ts"}),
                                 Change("c.ts"), Change("d.ts")};
  CHECK(problems_of(pair, placed({0, 3, 1, 2})) ==
        Problems{.order = {{.n = 1, .needs = 4, .mate = 4}}});
  const std::vector<Change> three{Change("a.ts").uses({"b.ts"}), Change("b.ts").uses({"c.ts"}),
                                  Change("c.ts").uses({"a.ts"})};
  CHECK(problems_of(three, placed({0, 1, 2})) ==
        Problems{.order = {{.n = 1, .needs = 2, .mate = 2}, {.n = 2, .needs = 3, .mate = 3}}});
  CHECK(problems_of(three, placed({0, 0, 1})) ==
        Problems{.order = {{.n = 1, .needs = 2, .mate = 2}}});
  CHECK(problems_of(three, placed({0, 0, 0})) == Problems{});
  const std::vector<Change> several{Change("main.cpp").uses({"a/x.hpp", "b/x.hpp"}),
                                    Change("a/x.hpp"), Change("b/x.hpp").uses({"main.cpp"})};
  CHECK(problems_of(several, placed({0, 1, 2})) ==
        Problems{.order = {{.n = 1, .needs = 3, .mate = 3}}});
}

TEST_CASE("a commit in a ring names the nearest later commit of that ring") {
  const std::vector<Change> two{Change("a.ts").uses({"b.ts", "c.ts"}),
                                Change("b.ts").uses({"a.ts"}), Change("c.ts").uses({"a.ts"})};
  CHECK(problems_of(two, placed({0, 1, 2})) ==
        Problems{.order = {{.n = 1, .needs = 3, .mate = 2}}});
  const std::vector<Change> outside{Change("a.ts").uses({"b.ts", "c.ts"}),
                                    Change("b.ts").uses({"a.ts"}), Change("c.ts"), Change("d.ts")};
  CHECK(problems_of(outside, placed({0, 2, 3, 1})) ==
        Problems{.order = {{.n = 1, .needs = 4, .mate = 3}}});
  const std::vector<Change> apart{Change("a.ts").uses({"d.ts"}), Change("b.ts").uses({"c.ts"}),
                                  Change("c.ts").uses({"b.ts"}), Change("d.ts").uses({"a.ts"})};
  CHECK(problems_of(apart, placed({0, 1, 2, 3})) ==
        Problems{.order = {{.n = 1, .needs = 4, .mate = 4}, {.n = 2, .needs = 3, .mate = 3}}});
}

TEST_CASE("commits that import each other in a chain can be put in order") {
  const std::vector<Change> chain{Change("a.ts").uses({"b.ts"}), Change("b.ts").uses({"c.ts"}),
                                  Change("c.ts")};
  CHECK(problems_of(chain, placed({0, 1, 2})) ==
        Problems{.order = {{.n = 1, .needs = 2}, {.n = 2, .needs = 3}}});
  CHECK(problems_of(chain, placed({2, 1, 0})) == Problems{});
}

TEST_CASE("an import back of a split file makes no ring when moving one commit is enough") {
  const std::vector<Change> files{Change("a.ts").uses({"b.ts"}).hunk(1, 1).hunk(9, 9),
                                  Change("b.ts").uses({"a.ts"})};
  CHECK(problems_of(files, placed({0, 1, 2})) == Problems{.order = {{.n = 2, .needs = 3}}});
  CHECK(problems_of(files, placed({0, 2, 1})) == Problems{});
}

TEST_CASE("a file outside the commits closes no ring") {
  const std::vector<Change> files{Change("a.ts").uses({"b.ts"}), Change("b.ts").uses({"c.ts"}),
                                  Change("c.ts").uses({"a.ts"})};
  Plan planned = placed({0, 1, 1});
  planned.spots[2] = {unplaced};
  CHECK(problems_of(files, planned) ==
        Problems{.order = {{.n = 1, .needs = 2}}, .unplaced = {"c.ts:0"}});
}

TEST_CASE("a file deleted before the commit that stops importing it is out of order") {
  const std::vector<Change> files{Change("main.cpp").used({"util.hpp"}), deleted("util.hpp")};
  CHECK(problems_of(files, placed({0, 1})) == Problems{});
  CHECK(problems_of(files, placed({1, 0})) == Problems{.order = {{.n = 1, .needs = 2}}});
}

TEST_CASE("a commit with a migration is never out of order, unless it only deletes them") {
  const std::string first = "db/migrations/1.py";
  const std::vector<Change> live{Change(first).uses({"lib.py"}), Change("lib.py")};
  CHECK(problems_of(live, placed({0, 1})) == Problems{});
  const std::vector<Change> dead{deleted(first), Change("lib.py").used({first})};
  CHECK(problems_of(dead, placed({0, 1})) == Problems{.order = {{.n = 1, .needs = 2}}});
  const std::vector<Change> beside{Change("a.py").uses({"lib.py"}), Change(first),
                                   Change("lib.py")};
  CHECK(problems_of(beside, placed({0, 0, 1})) == Problems{});
  CHECK(problems_of(beside, placed({0, 1, 2})) == Problems{.order = {{.n = 1, .needs = 3}}});
}

TEST_CASE("each unplaced piece is a problem, by its id") {
  const std::vector<Change> files{Change("a.cpp").hunk(3, 3, {"+a", "+b", "+c"}).hunk(9, 9),
                                  Change("b.cpp").uses({"a.cpp"}), Change("c.cpp")};
  Plan planned = placed({0, 0, 0, 0});
  planned.spots[0] = {in(0), unplaced, unplaced};
  planned.spots[2] = {unplaced};
  CHECK(problems_of(files, planned) == Problems{.unplaced = {"a.cpp:3/2-3", "b.cpp:0"}});
}

TEST_CASE("a commit that needs a file that is wholly left out is a problem") {
  const std::vector<Change> files{
      Change("a.cpp").uses({"new.cpp", "moved.cpp", "edited.cpp"}),
      Change("b.cpp").uses({"new.cpp"}), added("new.cpp").hunk(0, 1, {"+a", "+b"}),
      Change("moved.cpp").from("old.cpp").hunk(5, 5), Change("edited.cpp")};
  Plan planned = placed({0, 1, 1, 1, 1});
  planned.spots[4] = {left_out};
  CHECK(problems_of(files, planned) == Problems{.order = {{.n = 1, .needs = 2}},
                                                .left_out = {{.n = 1, .hunk = "edited.cpp:0"}},
                                                .left_out_ids = {"edited.cpp:0"}});
  planned = placed({0, 1, 0, 0, 0});
  planned.spots[2] = {left_out};
  CHECK(problems_of(files, planned) ==
        Problems{.left_out = {{.n = 1, .hunk = "new.cpp:0"}, {.n = 2, .hunk = "new.cpp:0"}},
                 .left_out_ids = {"new.cpp:0"}});
  planned.spots[4] = {left_out};
  planned.spots[3] = {left_out};
  CHECK(problems_of(files, planned) ==
        Problems{.left_out = {{.n = 1, .hunk = "edited.cpp:0"}, {.n = 2, .hunk = "new.cpp:0"}},
                 .left_out_ids = {"new.cpp:0", "moved.cpp:5", "edited.cpp:0"}});
  planned.spots[2] = {in(0), left_out};
  planned.spots[3] = {in(0)};
  CHECK(problems_of(files, planned) == Problems{.left_out = {{.n = 1, .hunk = "edited.cpp:0"}},
                                                .left_out_ids = {"new.cpp:0/2", "edited.cpp:0"}});
}

TEST_CASE("a commit with a migration still needs a new file that is left out") {
  const std::vector<Change> files{Change("db/migrations/1.py").uses({"lib.py"}), added("lib.py")};
  Plan planned = placed({0, 0});
  planned.spots[1] = {left_out};
  CHECK(problems_of(files, planned) ==
        Problems{.left_out = {{.n = 1, .hunk = "lib.py:0"}}, .left_out_ids = {"lib.py:0"}});
}

TEST_CASE("a file that isn't in any commit needs nothing") {
  const std::vector<Change> files{Change("a.cpp").uses({"b.cpp"}), Change("b.cpp")};
  Plan planned = placed({0, 0});
  planned.spots[0] = {left_out};
  CHECK(problems_of(files, planned) == Problems{.left_out_ids = {"a.cpp:0"}});
  planned.spots[0] = {unplaced};
  CHECK(problems_of(files, planned) == Problems{.unplaced = {"a.cpp:0"}});
}

TEST_CASE("a commit that holds nothing gives no problem of its own") {
  const std::vector<Change> files{Change("a.cpp").uses({"b.cpp"}), Change("b.cpp")};
  CHECK(problems_of(files, placed({2, 0})) == Problems{});
  Plan planned = placed({1, 0});
  planned.spots[0] = {unplaced};
  CHECK(problems_of(files, planned) == Problems{.unplaced = {"a.cpp:0"}});
}

TEST_CASE("a wait that no order can keep in a loop of over sixteen files is a warning") {
  const Problems small = in_loop(16, "f0");
  CHECK(small.order.size() == 16);
  CHECK(small.warnings.empty());
  const Problems big = in_loop(17, "f0");
  CHECK(big.order ==
        std::vector<OutOfOrder>{{.n = 1, .needs = 19, .mate = 2}, {.n = 18, .needs = 19}});
  CHECK(big.warnings.size() == 16);
  CHECK(big.warnings[0] == OutOfOrder{.n = 1, .needs = 2, .mate = 2});
}

TEST_CASE("a wait inside one commit of a loop of over sixteen files gives no warning") {
  std::vector<std::uint32_t> commits = plan_detail::index_list(18);
  commits.back() = 16;
  const Problems found = problems_of(loop_of(18, "f0"), placed(commits));
  CHECK(found.order.empty());
  CHECK(found.warnings.size() == 16);
  CHECK(found.warnings.back().n == 16);
}

TEST_CASE("a migration in a loop of over sixteen files gives no warning") {
  const Problems found = in_loop(17, "migrations/0");
  CHECK(found.order == std::vector<OutOfOrder>{{.n = 18, .needs = 19}});
  CHECK(found.warnings.size() == 15);
  CHECK(found.warnings[0].n == 2);
}

TEST_CASE("a plan with nothing but warnings is sound") {
  const std::vector<OutOfOrder> waits{{.n = 1, .needs = 2}};
  CHECK(sound(Problems{.warnings = waits}));
  CHECK_FALSE(sound(Problems{.order = waits}));
  CHECK_FALSE(sound(Problems{.unplaced = {"a.cpp:0"}}));
  CHECK_FALSE(sound(Problems{.left_out = {{.n = 1, .hunk = "a.cpp:0"}}}));
}
}
