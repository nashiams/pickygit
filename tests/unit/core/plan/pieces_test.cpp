#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "changes.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
using Cuts = std::vector<std::pair<std::string, std::size_t>>;

Cuts cuts(const std::vector<ChangedFile>& files) {
  Cuts found;
  const std::vector<Slot> slots = slots_of(files);
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    found.emplace_back(id_of(files, slots, Piece{.slot = slot}), slots[slot].signs.size());
  }
  return found;
}

const std::vector<ChangedFile> files{
    Change("a.cpp").hunk(1, 1, {"-a", "+b"}).hunk(9, 9, {"+c", " same", "+d", "-e"}),
    Change("b.cpp").hunk(4, 4, {"+x"}), Change("c.cpp").hunk(2, 2, {"-y"})};

Plan split() {
  Plan planned = placed({0, 0, 0, 1});
  planned.spots[1] = {Spot{.held = Held::commit, .commit = 0},
                      Spot{.held = Held::commit, .commit = 1}, Spot{.held = Held::unplaced}};
  return planned;
}
}

TEST_CASE("a text file is cut at its hunks, with the changed lines of each") {
  CHECK(cuts(files) == Cuts{{"a.cpp:1", 2}, {"a.cpp:9", 3}, {"b.cpp:4", 1}, {"c.cpp:2", 1}});
  CHECK(cuts({added("new.cpp").hunk(0, 1, {"+a", "+b"}),
              Change("run.sh").new_mode("100755").hunk(3, 3, {"+a"}).hunk(8, 9, {"+b"})}) ==
        Cuts{{"new.cpp:0", 2}, {"run.sh:3", 1}, {"run.sh:8", 1}});
}

TEST_CASE("a file with no hunk, a binary, a link and a file that was a link stay whole") {
  const std::vector<std::string> old_line{"-old"};
  const std::vector<std::string> new_line{"+new"};
  CHECK(cuts({added("moved.cpp").from("old.cpp").new_mode("")}) == Cuts{{"moved.cpp:0", 0}});
  CHECK(cuts({Change("big.psd").binary(true).hunk(1, 1, old_line).hunk(7, 7, new_line)}) ==
        Cuts{{"big.psd:0", 0}});
  CHECK(cuts({Change("link").link(true).hunk(1, 1, {"-old", "+new"})}) == Cuts{{"link:0", 2}});
  for (const std::string mode : {"120000", "160000"}) {
    CAPTURE(mode);
    CHECK(cuts({Change("was").old_mode(mode).hunk(1, 0, old_line).hunk(0, 1, new_line)}) ==
          Cuts{{"was:0", 2}});
  }
}

TEST_CASE("pieces are listed commit by commit, then the unplaced ones, then those left out") {
  Plan planned = placed({1, 1, 1, 0});
  planned.spots[1] = {Spot{.held = Held::commit, .commit = 1},
                      Spot{.held = Held::commit, .commit = 1}, Spot{.held = Held::left_out}};
  planned.spots[2] = {Spot{.held = Held::unplaced}};
  std::vector<std::vector<Piece>> listed;
  for (const auto& [spot, pieces] : pieces_of(planned)) {
    listed.push_back(pieces);
  }
  CHECK(listed ==
        std::vector<std::vector<Piece>>{{Piece{.slot = 3}},
                                        {Piece{.slot = 0}, Piece{.slot = 1, .lines = {0, 1}}},
                                        {Piece{.slot = 2}},
                                        {Piece{.slot = 1, .lines = {2}}}});
}

TEST_CASE("an id names a hunk, or the lines of it that it lists in rising order") {
  const std::vector<Slot> slots = slots_of(files);
  const std::map<std::string, std::uint32_t> slot_of{{"a.cpp:1", 0}, {"a.cpp:9", 1}};
  const auto named = [&](const std::string& id) {
    const std::optional<Piece> piece = piece_named(slots, slot_of, id);
    return piece ? id_of(files, slots, *piece) : "none";
  };
  for (const std::string id : {"a.cpp:1", "a.cpp:9", "a.cpp:9/2", "a.cpp:9/1,3", "a.cpp:9/2-3"}) {
    CHECK(named(id) == id);
  }
  CHECK(named("a.cpp:9/1,2-3") == "a.cpp:9/1-3");
  for (const std::string id :
       {"a.cpp", "a.cpp:2", "a.cpp:9/", "a.cpp:9/0", "a.cpp:9/4", "a.cpp:9/2,2", "a.cpp:9/2,1",
        "a.cpp:9/3-2", "a.cpp:9/x", "a.cpp:9/1-x"}) {
    CAPTURE(id);
    CHECK(named(id) == "none");
  }
}

TEST_CASE("a commit counts each file it holds a piece of once, and only the lines it holds") {
  CHECK(count(files, split()) ==
        Counts{.total = {.files = 3, .lines = 7},
               .commits = {{.files = 2, .lines = 4}, {.files = 2, .lines = 2}}});
}

TEST_CASE("a file with two hunks after another file in the commit counts once") {
  const std::vector<ChangedFile> swapped{files[1], files[0]};
  CHECK(count(swapped, placed({0, 0, 0})) ==
        Counts{.total = {.files = 2, .lines = 6}, .commits = {{.files = 2, .lines = 6}}});
  const Pieces pieces = pieces_of(placed({0, 0, 0}));
  CHECK(files_in(slots_of(swapped), pieces.at(Spot{.held = Held::commit, .commit = 0})) ==
        std::vector<std::uint32_t>{0, 1});
}

TEST_CASE("what is unplaced or left out counts in the total and in no commit") {
  Plan planned = placed({0, 0, 0, 0});
  planned.spots[0] = {Spot{.held = Held::unplaced}};
  planned.spots[3] = {Spot{.held = Held::left_out}};
  CHECK(count(files, planned) ==
        Counts{.total = {.files = 3, .lines = 7}, .commits = {{.files = 2, .lines = 4}}});
}

TEST_CASE("a commit is mechanical when all it holds are assets or links beside them") {
  const std::vector<ChangedFile> mixed{asset("img/logo.png"), Change("img/latest").link(true),
                                       config("img/about.txt"), config("b.json"), Change("c.cpp")};
  Plan planned = placed({0, 1, 2, 3, 1});
  CHECK(mechanical(mixed, planned) == std::vector<bool>{true, false, false, false});
  planned = placed({0, 1, 0, 0, 0});
  planned.spots[2] = {Spot{.held = Held::unplaced}};
  planned.spots[3] = {Spot{.held = Held::left_out}};
  planned.spots[4] = {Spot{.held = Held::left_out}};
  CHECK(mechanical(mixed, planned) == std::vector<bool>{true, true});
}
}
