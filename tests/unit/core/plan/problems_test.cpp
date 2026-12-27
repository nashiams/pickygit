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

std::vector<ChangedFile> random_change(std::mt19937& random) {
  const auto below = [&random](std::uint32_t limit) {
    return static_cast<std::uint32_t>(random() % limit);
  };
  const std::uint32_t size = 2 + below(9);
  std::vector<std::string> paths;
  for (std::uint32_t at = 0; at < size; ++at) {
    const std::string folder = std::vector<std::string>{"a/", "b/", "db/migrations/"}[below(3)];
    paths.push_back(folder + std::to_string(at) + (below(4) == 0 ? "_test.go" : ".go"));
  }
  std::vector<ChangedFile> files;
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
}

TEST_CASE("a plan from the rules has no problem") {
  std::mt19937 random(1);
  for (std::uint32_t round = 0; round < 3000; ++round) {
    const std::vector<ChangedFile> files = random_change(random);
    CAPTURE(round);
    REQUIRE(problems(files, plan(files)) == Problems{});
  }
}

TEST_CASE("a commit before what it imports is one problem, naming the highest commit it needs") {
  const std::vector<ChangedFile> files{Change("a.cpp").uses({"b.cpp", "c.cpp"}),
                                       Change("a2.cpp").uses({"b.cpp"}), Change("b.cpp"),
                                       Change("c.cpp").uses({"b.cpp"}), Change("d.cpp")};
  CHECK(problems(files, placed({2, 2, 0, 1, 3})) == Problems{});
  CHECK(problems(files, placed({0, 0, 1, 2, 3})) == Problems{.order = {{.n = 1, .needs = 3}}});
  CHECK(problems(files, placed({1, 1, 3, 0, 2})) ==
        Problems{.order = {{.n = 1, .needs = 4}, {.n = 2, .needs = 4}}});
  CHECK(problems(files, placed({0, 0, 0, 0, 0})) == Problems{});
}

TEST_CASE("an import that several files answer needs all of them") {
  const std::vector<ChangedFile> files{Change("main.cpp").tails({"x.hpp"}), Change("a/x.hpp"),
                                       Change("b/x.hpp")};
  CHECK(problems(files, placed({2, 0, 1})) == Problems{});
  CHECK(problems(files, placed({1, 0, 2})) == Problems{.order = {{.n = 2, .needs = 3}}});
  CHECK(problems(files, placed({1, 2, 0})) == Problems{.order = {{.n = 2, .needs = 3}}});
  std::vector<ChangedFile> kept = files;
  kept[0].old_imports = kept[0].imports;
  CHECK(problems(kept, placed({1, 0, 2})) == Problems{.order = {{.n = 2, .needs = 3}}});
}

TEST_CASE("a split file is out of order only when all of it comes before all of the other") {
  const std::vector<ChangedFile> files{Change("a.cpp").uses({"b.cpp"}).hunk(1, 1).hunk(9, 9),
                                       Change("b.cpp").hunk(1, 1).hunk(9, 9)};
  CHECK(problems(files, placed({0, 2, 1, 1})) == Problems{});
  CHECK(problems(files, placed({1, 1, 0, 2})) == Problems{});
  CHECK(problems(files, placed({0, 1, 2, 3})) == Problems{.order = {{.n = 2, .needs = 3}}});
}

TEST_CASE("a file deleted before the commit that stops importing it is out of order") {
  const std::vector<ChangedFile> files{Change("main.cpp").used({"util.hpp"}), deleted("util.hpp")};
  CHECK(problems(files, placed({0, 1})) == Problems{});
  CHECK(problems(files, placed({1, 0})) == Problems{.order = {{.n = 1, .needs = 2}}});
}

TEST_CASE("a commit with a migration is never out of order, unless it only deletes them") {
  const std::string first = "db/migrations/1.py";
  const std::vector<ChangedFile> live{Change(first).uses({"lib.py"}), Change("lib.py")};
  CHECK(problems(live, placed({0, 1})) == Problems{});
  const std::vector<ChangedFile> dead{deleted(first), Change("lib.py").used({first})};
  CHECK(problems(dead, placed({0, 1})) == Problems{.order = {{.n = 1, .needs = 2}}});
  const std::vector<ChangedFile> beside{Change("a.py").uses({"lib.py"}), Change(first),
                                        Change("lib.py")};
  CHECK(problems(beside, placed({0, 0, 1})) == Problems{});
  CHECK(problems(beside, placed({0, 1, 2})) == Problems{.order = {{.n = 1, .needs = 3}}});
}

TEST_CASE("each unplaced piece is a problem, by its id") {
  const std::vector<ChangedFile> files{Change("a.cpp").hunk(3, 3, {"+a", "+b", "+c"}).hunk(9, 9),
                                       Change("b.cpp").uses({"a.cpp"}), Change("c.cpp")};
  Plan planned = placed({0, 0, 0, 0});
  planned.spots[0] = {in(0), unplaced, unplaced};
  planned.spots[2] = {unplaced};
  CHECK(problems(files, planned) == Problems{.unplaced = {"a.cpp:3/2-3", "b.cpp:0"}});
}

TEST_CASE("a commit that imports a new or renamed file left out is a problem") {
  const std::vector<ChangedFile> files{
      Change("a.cpp").uses({"new.cpp", "moved.cpp", "edited.cpp"}),
      Change("b.cpp").uses({"new.cpp"}), added("new.cpp").hunk(0, 1, {"+a", "+b"}),
      Change("moved.cpp").from("old.cpp").hunk(5, 5), Change("edited.cpp")};
  Plan planned = placed({0, 1, 1, 1, 1});
  planned.spots[4] = {left_out};
  CHECK(problems(files, planned) ==
        Problems{.order = {{.n = 1, .needs = 2}}, .left_out_ids = {"edited.cpp:0"}});
  planned = placed({0, 1, 0, 0, 0});
  planned.spots[2] = {left_out};
  CHECK(problems(files, planned) ==
        Problems{.left_out = {{.n = 1, .hunk = "new.cpp:0"}, {.n = 2, .hunk = "new.cpp:0"}},
                 .left_out_ids = {"new.cpp:0"}});
  planned.spots[4] = {left_out};
  planned.spots[3] = {left_out};
  CHECK(problems(files, planned) ==
        Problems{.left_out = {{.n = 1, .hunk = "moved.cpp:5"}, {.n = 2, .hunk = "new.cpp:0"}},
                 .left_out_ids = {"new.cpp:0", "moved.cpp:5", "edited.cpp:0"}});
  planned.spots[2] = {in(0), left_out};
  planned.spots[3] = {in(0)};
  CHECK(problems(files, planned) == Problems{.left_out_ids = {"new.cpp:0/2", "edited.cpp:0"}});
}

TEST_CASE("a commit with a migration still needs a new file that is left out") {
  const std::vector<ChangedFile> files{Change("db/migrations/1.py").uses({"lib.py"}),
                                       added("lib.py")};
  Plan planned = placed({0, 0});
  planned.spots[1] = {left_out};
  CHECK(problems(files, planned) ==
        Problems{.left_out = {{.n = 1, .hunk = "lib.py:0"}}, .left_out_ids = {"lib.py:0"}});
}

TEST_CASE("a file that isn't in any commit needs nothing") {
  const std::vector<ChangedFile> files{Change("a.cpp").uses({"b.cpp"}), Change("b.cpp")};
  Plan planned = placed({0, 0});
  planned.spots[0] = {left_out};
  CHECK(problems(files, planned) == Problems{.left_out_ids = {"a.cpp:0"}});
  planned.spots[0] = {unplaced};
  CHECK(problems(files, planned) == Problems{.unplaced = {"a.cpp:0"}});
}

TEST_CASE("a commit that holds nothing gives no problem of its own") {
  const std::vector<ChangedFile> files{Change("a.cpp").uses({"b.cpp"}), Change("b.cpp")};
  CHECK(problems(files, placed({2, 0})) == Problems{});
  Plan planned = placed({1, 0});
  planned.spots[0] = {unplaced};
  CHECK(problems(files, planned) == Problems{.unplaced = {"a.cpp:0"}});
}
}
