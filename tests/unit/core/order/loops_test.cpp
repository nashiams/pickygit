#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
constexpr std::uint32_t paths = 0;
constexpr std::uint32_t words = 1;
constexpr std::uint32_t folders = 2;

std::string nth(const std::string& folder, std::uint32_t at) {
  return folder + (at < 10 ? "/0" : "/") + std::to_string(at) + ".txt";
}

std::vector<Change> ring(const std::string& folder, std::uint32_t files, std::uint32_t step,
                         std::uint32_t last_step) {
  std::vector<Change> changes;
  for (const std::uint32_t at : plan_detail::indexes(files)) {
    const bool last = at + 1 == files;
    changes.push_back(
        Change(nth(folder, at)).uses({nth(folder, last ? 0 : at + 1)}, last ? last_step : step));
  }
  return changes;
}

std::vector<Change> both(std::vector<Change> one, const std::vector<Change>& other) {
  std::ranges::copy(other, std::back_inserter(one));
  return one;
}

Shown in_order(const std::string& folder, std::uint32_t files) {
  Shown shown;
  for (const std::uint32_t at : plan_detail::indexes(files)) {
    shown.push_back(nth(folder, at));
  }
  return shown;
}
}

TEST_CASE("a loop of sixteen files is one commit, and the waits of a larger one give way") {
  CHECK(shown(ring("a", 16, words, words)).size() == 1);
  CHECK(shown(ring("a", 17, words, words)) == in_order("a", 17));
}

TEST_CASE("the weakest waits of a large loop give way first") {
  Shown from_the_end = in_order("a", 17);
  std::ranges::reverse(from_the_end);
  CHECK(shown(ring("a", 17, paths, words)) == from_the_end);
  CHECK(shown(ring("a", 17, paths, folders)) == from_the_end);
  CHECK(shown(ring("a", 17, words, folders)) == from_the_end);
}

TEST_CASE("a small loop is joined beside a large one of the same strength") {
  Shown expected = in_order("a", 17);
  expected.emplace_back("b/00.txt b/01.txt");
  CHECK(shown(both(ring("a", 17, words, words), ring("b", 2, words, words))) == expected);
  expected = in_order("b", 17);
  expected.emplace(expected.begin(), "a/00.txt a/01.txt");
  CHECK(shown(both(ring("a", 2, words, words), ring("b", 17, words, words))) == expected);
}

TEST_CASE("a file of a large loop still waits for a file outside it") {
  Shown expected = in_order("a", 17);
  expected.emplace(expected.begin(), "z.txt");
  std::vector<Change> changes = ring("a", 17, words, words);
  changes[0].uses({"z.txt"}, words);
  changes.emplace_back("z.txt");
  CHECK(shown(changes) == expected);
}

TEST_CASE("a loop counts every file of its commits, and commits stay whole") {
  const auto pair = [](std::uint32_t files) {
    std::vector<Change> changes;
    for (const std::string& folder : std::vector<std::string>{"a", "b"}) {
      for (const std::uint32_t at : plan_detail::indexes(files)) {
        changes.push_back(Change(nth(folder, at)).beside(nth(folder, 0)));
      }
      changes[changes.size() - files].uses({nth(folder == "a" ? "b" : "a", 0)});
    }
    return changes;
  };
  CHECK(shown(pair(8)).size() == 1);
  CHECK(shown(pair(9)).size() == 2);
}
}
