#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/group/group.hpp"

namespace pickygit {
namespace {
using Paths = std::vector<std::string>;
using Leaders = std::vector<std::uint32_t>;

Leaders groups_of(const std::vector<Weights>& files) {
  return pickygit::groups_of(files, plan_detail::index_list(files.size()));
}

Paths grouped(const Documents& documents,
              const std::vector<std::pair<std::string, std::set<std::string>>>& files) {
  std::vector<Weights> weights;
  for (const auto& [path, words] : files) {
    weights.push_back(weights_of(path, Said{.words = words, .edits = {}}, documents));
  }
  Paths leaders;
  for (const std::uint32_t leader : groups_of(weights)) {
    leaders.push_back(files[leader].first);
  }
  return leaders;
}

Weights one(const std::string& key, std::uint64_t value) { return Weights{{key, value}}; }
}

TEST_CASE("files group by the rare words they share, a file with no words stays alone") {
  const Documents documents{.count = 100,
                            .holding = {{"alpha", 40},
                                        {"beta", 3},
                                        {"delta", 0},
                                        {"epsilon", 5},
                                        {"eta", 2},
                                        {"gamma", 1},
                                        {"theta", 9},
                                        {"zeta", 0}}};
  CHECK(grouped(documents, {{"NOTES.md", {}},
                            {"a/x.cpp", {"alpha", "beta", "gamma"}},
                            {"a/y.cpp", {"alpha", "beta", "delta"}},
                            {"b/w.cpp", {"eta", "theta", "zeta"}},
                            {"b/z.cpp", {"alpha", "epsilon"}},
                            {"c/w.md", {"eta", "zeta"}}}) ==
        Paths{"NOTES.md", "a/x.cpp", "a/x.cpp", "b/w.cpp", "b/z.cpp", "b/w.cpp"});
}

TEST_CASE("equal scores join by smallest path first and end in one group") {
  const Documents documents{.count = 10, .holding = {{"same", 1}}};
  CHECK(grouped(documents, {{"p0/f.x", {"same"}},
                            {"p1/f.x", {"same"}},
                            {"p2/f.x", {"same"}},
                            {"p3/f.x", {"same"}},
                            {"p4/f.x", {"same"}}}) ==
        Paths{"p0/f.x", "p0/f.x", "p0/f.x", "p0/f.x", "p0/f.x"});
}

TEST_CASE("twenty alike files in one folder join across posting windows") {
  const Documents documents{.count = 50, .holding = {{"new", 0}, {"old", 7}}};
  CHECK(grouped(documents,
                {{"s/f00.x", {"new", "old", "only0"}},  {"s/f01.x", {"new", "old", "only1"}},
                 {"s/f02.x", {"new", "old", "only2"}},  {"s/f03.x", {"new", "old", "only3"}},
                 {"s/f04.x", {"new", "old", "only4"}},  {"s/f05.x", {"new", "old", "only5"}},
                 {"s/f06.x", {"new", "old", "only6"}},  {"s/f07.x", {"new", "old", "only7"}},
                 {"s/f08.x", {"new", "old", "only8"}},  {"s/f09.x", {"new", "old", "only9"}},
                 {"s/f10.x", {"new", "old", "only10"}}, {"s/f11.x", {"new", "old", "only11"}},
                 {"s/f12.x", {"new", "old", "only12"}}, {"s/f13.x", {"new", "old", "only13"}},
                 {"s/f14.x", {"new", "old", "only14"}}, {"s/f15.x", {"new", "old", "only15"}},
                 {"s/f16.x", {"new", "old", "only16"}}, {"s/f17.x", {"new", "old", "only17"}},
                 {"s/f18.x", {"new", "old", "only18"}}, {"s/f19.x", {"new", "old", "only19"}}}) ==
        Paths{"s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x",
              "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x",
              "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x", "s/f00.x"});
}

TEST_CASE("two folders that share words inside each folder give two groups") {
  const Documents documents{.count = 30, .holding = {}};
  CHECK(grouped(documents, {{"a/1.py", {"green", "red"}},
                            {"a/2.py", {"blue", "green", "red"}},
                            {"b/1.py", {"cat", "dog"}},
                            {"b/2.py", {"cat", "cow", "dog"}}}) ==
        Paths{"a/1.py", "a/1.py", "b/1.py", "b/1.py"});
}

TEST_CASE("the score that joins two files falls with each doubling of the files, from 8 on") {
  const std::vector<std::pair<std::size_t, std::uint64_t>> least{
      {2, 773094114},  {7, 773094114},  {8, 579820585},   {15, 579820585},
      {16, 463856468}, {32, 386547057}, {127, 331326049}, {128, 289910293}};
  for (const auto& [count, score] : least) {
    CAPTURE(count);
    std::vector<Weights> files(count);
    files[0] = one("x", 1);
    files[1] = one("x", score);
    CHECK(groups_of(files)[1] == 0);
    files[1] = one("x", score - 1);
    CHECK(groups_of(files)[1] == 1);
  }
  CHECK(groups_of(std::vector<Weights>{}) == Leaders{});
}

TEST_CASE("a file joins a group by its average score with the group's files") {
  const std::vector<Weights> below{one("y", 65536), {{"x", 65536}, {"y", 17700}}, one("x", 65536)};
  CHECK(groups_of(below) == Leaders{0, 1, 1});
  const std::vector<Weights> above{
      {{"y", 65536}, {"z", 65536}}, {{"x", 65536}, {"y", 17700}}, {{"x", 65536}, {"z", 7100}}};
  CHECK(groups_of(above) == Leaders{0, 0, 0});
  const std::vector<Weights> after_a_solo{
      one("z", 65536), one("x", 65536), {{"x", 65536}, {"y", 17700}}, one("y", 65536)};
  CHECK(groups_of(after_a_solo) == Leaders{0, 1, 1, 3});
  const std::vector<Weights> shared_first{
      one("z", 65536), {{"x", 65536}, {"y", 17700}}, one("x", 65536), one("y", 65536)};
  CHECK(groups_of(shared_first) == Leaders{0, 1, 1, 3});
}

TEST_CASE("files that are one unit from the start join others by the average of all its files") {
  const auto with = [](std::uint64_t third, const Leaders& units) {
    return pickygit::groups_of(
        std::vector<Weights>{one("same", 65536), one("other", 65536), one("same", third)}, units);
  };
  CHECK(with(23592, {0, 1, 2}) == Leaders{0, 1, 0});
  CHECK(with(23592, {0, 0, 2}) == Leaders{0, 0, 2});
  CHECK(with(23593, {0, 0, 2}) == Leaders{0, 0, 0});
  CHECK(with(65536, {0, 1, 1}) == Leaders{0, 0, 0});
}

TEST_CASE("a group proposes the next 8 groups holding an entry, not the 9th") {
  std::vector<Weights> eighth{one("x", 65536)};
  std::vector<Weights> ninth{one("x", 65536)};
  for (const std::size_t at : std::views::iota(std::size_t{1}, std::size_t{8})) {
    eighth.push_back({{"u" + std::to_string(at), 65536}, {"x", 1000}});
    ninth.push_back({{"x", 1000}, {"y", 65536}});
  }
  ninth.push_back({{"x", 1000}, {"y", 65536}});
  eighth.push_back(one("x", 65536));
  ninth.push_back(one("x", 65536));
  CHECK(groups_of(eighth) == Leaders{0, 1, 2, 3, 4, 5, 6, 7, 0});
  CHECK(groups_of(ninth) == Leaders{0, 1, 1, 1, 1, 1, 1, 1, 1, 9});
}

TEST_CASE("a group proposes through its 32 rarest shared entries only") {
  for (const std::size_t pairs : {std::size_t{31}, std::size_t{32}}) {
    CAPTURE(pairs);
    Weights first{{"common", 65536}};
    std::vector<Weights> files{{}, one("common", 65536), one("common", 1)};
    for (const std::size_t at : std::views::iota(std::size_t{}, pairs)) {
      const std::string key = "pair" + std::to_string(at + 10);
      first.emplace(key, 1);
      files.push_back(one(key, 1));
    }
    for (const std::size_t at : std::views::iota(std::size_t{}, std::size_t{40})) {
      first.emplace("solo" + std::to_string(at + 10), 1);
    }
    files[0] = first;
    Leaders want(files.size());
    std::iota(want.begin(), want.end(), std::uint32_t{});
    want[1] = pairs == 31 ? 0 : 1;
    CHECK(groups_of(files) == want);
  }
}

TEST_CASE("joining stops after twice the bit width of the file count in rounds") {
  std::vector<Weights> files{{{"x0", 262144}, {"x1", 262144}}};
  for (const std::size_t at : std::views::iota(std::size_t{}, std::size_t{15})) {
    files.push_back(one(at < 8 ? "x0" : "x1", 21537));
  }
  CHECK(groups_of(files) == Leaders{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 11, 12, 13, 14, 15});
}

TEST_CASE("a score exactly at the threshold joins") {
  for (const std::uint64_t last : {std::uint64_t{36864}, std::uint64_t{36863}}) {
    CAPTURE(last);
    std::vector<Weights> files(25, one("x", 131072));
    files[0].emplace("y", 196608);
    files.push_back(one("y", last));
    files.resize(128);
    CHECK(groups_of(files)[24] == 0);
    CHECK(groups_of(files)[25] == (last == 36864 ? 0 : 25));
  }
}
}
