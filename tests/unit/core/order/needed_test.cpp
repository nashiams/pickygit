#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"

namespace pickygit {
namespace {
constexpr std::uint32_t words = 1;

std::vector<Change> nine(const std::string& folder, Change first) {
  std::vector<Change> changes{first.beside(folder + "/1.txt")};
  for (const std::uint32_t at : plan_detail::indexes(8)) {
    changes.push_back(
        Change(folder + "/" + std::to_string(at + 1) + ".txt").beside(folder + "/1.txt"));
  }
  return changes;
}

std::string rest_of(const std::string& folder) {
  std::string names;
  for (const std::uint32_t at : plan_detail::indexes(8)) {
    names += (at == 0 ? "" : " ") + folder + "/" + std::to_string(at + 1) + ".txt";
  }
  return names;
}

std::vector<Change> both(std::vector<Change> one, const std::vector<Change>& other) {
  one.insert(one.end(), other.begin(), other.end());
  return one;
}

std::vector<Change> looped(const Change& user, const Change& needed) {
  std::vector<Change> changes = both(nine("a", user), nine("b", needed));
  changes[10].uses({"a/1.txt"});
  return changes;
}

std::vector<Change> tangle(std::mt19937& random) {
  const auto below = [&random](std::size_t limit) {
    return static_cast<std::uint32_t>(random() % limit);
  };
  std::vector<std::string> paths;
  for (const std::uint32_t at : plan_detail::indexes(4 + below(56))) {
    paths.push_back("d" + std::to_string(at) + "/n" + std::to_string(at) + ".zz");
  }
  std::vector<Change> changes;
  for (const std::string& path : paths) {
    const std::uint32_t kind = below(6);
    changes.push_back(kind == 0   ? added(path)
                      : kind == 1 ? deleted(path)
                      : kind == 2 ? Change(path).from("old/" + path)
                                  : Change(path));
    for (std::uint32_t edge = kind == 1 ? 0 : below(4); edge > 0; --edge) {
      const std::string& other = paths[below(paths.size())];
      changes.back().uses({other}, below(3)).used({paths[below(paths.size())]});
    }
  }
  return changes;
}

const std::string a = "a/0.txt " + rest_of("a");
const std::string b = "b/0.txt " + rest_of("b");
}

TEST_CASE("a new file goes before the first commit that needs it") {
  const std::vector<Change> changes = looped(Change("a/0.txt").uses({"b/0.txt"}), added("b/0.txt"));
  CHECK(shown(changes) == Shown{"b/0.txt", a, rest_of("b")});
  CHECK(problems_of(changes, plan(changes)).warnings.empty());
}

TEST_CASE("a renamed file goes before the first commit that needs it") {
  const Change renamed = Change("b/0.txt").from("old.txt");
  CHECK(shown(looped(Change("a/0.txt").uses({"b/0.txt"}), renamed)) ==
        Shown{"b/0.txt", a, rest_of("b")});
}

TEST_CASE("a file goes before the commit that deletes what it named") {
  const Change user = Change("b/0.txt").used({"a/0.txt"});
  CHECK(shown(looped(deleted("a/0.txt"), user)) == Shown{"b/0.txt", a, rest_of("b")});
}

TEST_CASE("an edited file, or a new one known by its name only, stays in its commit") {
  const Shown as_before{a, b};
  CHECK(shown(looped(Change("a/0.txt").uses({"b/0.txt"}), Change("b/0.txt"))) == as_before);
  CHECK(shown(looped(Change("a/0.txt").uses({"b/0.txt"}, words), added("b/0.txt"))) == as_before);
}

TEST_CASE("new files that need each other go together in the earlier commit") {
  const Change one = added("a/0.txt").uses({"b/0.txt"});
  const Change other = added("b/0.txt").uses({"a/0.txt"});
  CHECK(shown(looped(one, other)) == Shown{"a/0.txt " + rest_of("a") + " b/0.txt", rest_of("b")});
}

TEST_CASE("what a needed file needs goes before it, near or far") {
  std::vector<Change> changes =
      looped(Change("a/0.txt").uses({"b/0.txt"}), added("b/0.txt").uses({"c/0.txt"}));
  changes = both(changes, nine("c", added("c/0.txt")));
  changes[19].uses({"a/1.txt"});
  CHECK(shown(changes) == Shown{"c/0.txt", "b/0.txt", a, rest_of("b"), rest_of("c")});
}

TEST_CASE("a needed file brings what it waits for, so the plan has no problem") {
  std::vector<Change> changes =
      looped(Change("a/0.txt").uses({"b/0.txt"}), added("b/0.txt").uses({"c.txt"}, words));
  for (const std::string folder : {"d", "e"}) {
    changes = both(changes, nine(folder, Change(folder + "/0.txt").uses({"a/1.txt"})));
  }
  changes.emplace_back("c.txt");
  CHECK(shown(changes) == Shown{"c.txt", "b/0.txt", a, rest_of("b"), "d/0.txt " + rest_of("d"),
                                "e/0.txt " + rest_of("e")});
  CHECK(problems_of(changes, plan(changes)).order.empty());
}
TEST_CASE("a plan from the rules has no order problem, however its files wait for each other") {
  std::mt19937 random(7);
  std::uint32_t warned{};
  for (const std::uint32_t round : plan_detail::indexes(2000)) {
    CAPTURE(round);
    const std::vector<Change> changes = tangle(random);
    const Problems found = problems_of(changes, plan(changes));
    REQUIRE(found.order.empty());
    warned += found.warnings.empty() ? 0U : 1U;
  }
  CHECK(warned > 50);
}
}
