#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/apply/scripts.hpp"
#include "core/apply/steps.hpp"
#include "core/diff/diff.hpp"
#include "core/edit/model.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/trees.hpp"
#include "edits.hpp"

namespace pickygit {
namespace {
using Tree = std::map<std::string, std::pair<std::string, std::string>>;
using Texts = std::map<std::uint32_t, BothTexts>;

constexpr std::string_view id_head = "id of ";

struct RandomChange {
  std::vector<ChangedFile> files{};
  std::vector<Script> scripts{};
  Texts texts{};
  Tree before{};
  Tree after{};
};

struct Seen {
  std::size_t split{};
  std::size_t renamed{};
  std::size_t replaced{};
};

bool clash(const std::string& one, const std::string& other) {
  return one.starts_with(other + "/") || other.starts_with(one + "/");
}

std::vector<std::string> random_paths(Chance& chance) {
  std::vector<std::string> pool{"a", "a/b", "a/b/c", "a/d", "a.b", "a0", "b", "b/a", "c"};
  std::vector<std::string> paths;
  while (!pool.empty()) {
    const std::string path = pool[chance.below(pool.size())];
    std::erase(pool, path);
    if (!chance.one_in(3) && std::ranges::none_of(paths, [&path](const std::string& other) {
          return clash(path, other);
        })) {
      paths.push_back(path);
    }
  }
  return paths;
}

std::string random_mode(Chance& chance) { return chance.one_in(3) ? "100755" : "100644"; }

void change_file(RandomChange& change, Chance& chance, const std::string& old_path,
                 const std::string& new_path) {
  const std::string signs = old_path.empty() ? "+" : new_path.empty() ? "-" : "    +-";
  const bool binary = chance.one_in(8);
  Script script = chance.one_in(8) ? Script{} : random_script(chance, signs);
  const std::size_t changes = changes_in(script);
  const BothTexts texts =
      binary ? BothTexts{.old_text = "old", .new_text = "new"}
             : BothTexts{.old_text = text_of(script, std::vector<bool>(changes, false)),
                         .new_text = text_of(script, std::vector<bool>(changes, true))};
  ChangedFile file{.diff = FileDiff{.old_path = old_path.empty() ? new_path : old_path,
                                    .new_path = new_path.empty() ? old_path : new_path},
                   .binary = binary};
  if (!old_path.empty()) {
    file.diff.old_mode = random_mode(chance);
    change.before[old_path] = {file.diff.old_mode, texts.old_text};
  }
  if (!new_path.empty()) {
    file.diff.new_mode = random_mode(chance);
    file.diff.new_id = std::string(id_head) + texts.new_text;
    change.after[new_path] = {file.diff.new_mode, texts.new_text};
  }
  if (!binary) {
    file.diff.hunks = hunks_of(script, chance.below(4));
  }
  if (old_path != new_path || change.before[old_path] != change.after[new_path]) {
    change.texts.emplace(static_cast<std::uint32_t>(change.files.size()), texts);
    change.files.push_back(std::move(file));
    change.scripts.push_back(std::move(script));
  }
}

RandomChange random_change(Chance& chance) {
  RandomChange change;
  std::vector<std::string> gone = random_paths(chance);
  std::vector<std::string> fresh = random_paths(chance);
  for (const std::string& path : std::vector<std::string>(gone)) {
    if (std::erase(fresh, path) > 0) {
      std::erase(gone, path);
      change_file(change, chance, path, path);
    }
  }
  while (!gone.empty() && !fresh.empty() && !chance.one_in(3)) {
    change_file(change, chance, gone.back(), fresh.back());
    gone.pop_back();
    fresh.pop_back();
  }
  for (const std::string& path : gone) {
    change_file(change, chance, path, "");
  }
  for (const std::string& path : fresh) {
    change_file(change, chance, "", path);
  }
  return change;
}

Plan random_plan(Chance& chance, std::span<const Slot> slots) {
  Plan planned{.commits = std::vector<Commit>(1 + chance.below(4)), .spots = {}};
  const auto spot = [&] {
    return chance.one_in(6)    ? left_out
           : chance.one_in(12) ? unplaced
                               : in(chance.below(planned.commits.size()));
  };
  for (const Slot& slot : slots) {
    std::vector<Spot> spots{spot()};
    if (slot.hunk && chance.one_in(2)) {
      while (spots.size() < slot.signs.size()) {
        spots.push_back(spot());
      }
    }
    planned.spots.push_back(canonical(spots));
  }
  return planned;
}

std::vector<std::vector<std::uint32_t>> steps_of(std::span<const Slot> slots, const Plan& planned,
                                                 std::size_t files) {
  std::vector<std::vector<std::uint32_t>> steps(files);
  for (std::size_t slot = 0; slot < slots.size(); ++slot) {
    std::vector<Spot> spots = planned.spots[slot];
    spots.resize(width(slots[slot]), Spot(spots[0]));
    for (const Spot& spot : spots) {
      steps[slots[slot].file].push_back(spot.held == Held::commit
                                            ? spot.commit
                                            : static_cast<std::uint32_t>(planned.commits.size()));
    }
  }
  return steps;
}

Tree tree_after(const RandomChange& change, const std::vector<std::vector<std::uint32_t>>& steps,
                std::uint32_t step, Seen& seen) {
  Tree tree = change.before;
  std::vector<std::string> brought;
  for (std::uint32_t at = 0; at < change.files.size(); ++at) {
    const ChangedFile& file = change.files[at];
    const FileDiff& diff = file.diff;
    const bool whole = std::ranges::max(steps[at]) <= step;
    if (std::ranges::min(steps[at]) > step) {
      continue;
    }
    std::vector<bool> placed_lines;
    for (const std::uint32_t each : steps[at]) {
      placed_lines.push_back(each <= step);
    }
    const std::string text =
        file.binary ? change.texts.at(at).new_text : text_of(change.scripts[at], placed_lines);
    tree.erase(diff.old_path);
    if (!diff.new_mode.empty()) {
      tree[diff.new_path] = {diff.new_mode, text};
    } else if (!whole) {
      tree[diff.old_path] = {diff.old_mode, text};
    }
    if (diff.old_mode.empty() || diff.old_path != diff.new_path) {
      brought.push_back(diff.new_path);
    }
  }
  for (const std::string& path : brought) {
    seen.replaced +=
        std::erase_if(tree, [&path](const auto& file) { return clash(file.first, path); });
  }
  return tree;
}

void check(const RandomChange& change, const Plan& planned, Seen& seen) {
  const std::vector<Slot> slots = slots_of(change.files);
  const std::vector<std::vector<std::uint32_t>> steps =
      steps_of(slots, planned, change.files.size());
  Texts texts;
  std::vector<std::uint32_t> split;
  bool rest = false;
  for (std::uint32_t file = 0; file < change.files.size(); ++file) {
    if (std::ranges::min(steps[file]) != std::ranges::max(steps[file])) {
      split.push_back(file);
      texts.emplace(file, change.texts.at(file));
      const FileDiff& diff = change.files[file].diff;
      seen.renamed += diff.old_path != diff.new_path ? 1U : 0U;
    }
    rest = rest || std::ranges::max(steps[file]) == planned.commits.size();
  }
  seen.split += split.size();
  REQUIRE(split_files(slots, planned) == split);
  const TreeSteps built = tree_steps(change.files, slots, planned, texts);
  REQUIRE(built.cannot_split.empty());
  REQUIRE(built.steps.size() == planned.commits.size() + (rest ? 1U : 0U));
  Tree tree = change.before;
  for (std::uint32_t step = 0; step < built.steps.size(); ++step) {
    CAPTURE(step);
    for (const std::string& path : built.steps[step].removed) {
      REQUIRE(tree.erase(path) == 1);
    }
    for (const Entry& entry : built.steps[step].entries) {
      tree[entry.path] = {entry.mode,
                          entry.id.empty() ? entry.text : entry.id.substr(id_head.size())};
    }
    REQUIRE(tree == tree_after(change, steps, step, seen));
  }
  REQUIRE(tree == change.after);
}
}

TEST_CASE("any plan for any change steps from the old files to the new, piece by piece") {
  Chance chance{.random = std::mt19937(11)};
  Seen seen;
  for (std::uint32_t round = 0; round < 1500; ++round) {
    CAPTURE(round);
    const RandomChange change = random_change(chance);
    check(change, random_plan(chance, slots_of(change.files)), seen);
  }
  CHECK(seen.split > 300);
  CHECK(seen.renamed > 100);
  CHECK(seen.replaced > 100);
}
}
