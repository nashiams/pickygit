#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <random>
#include <ranges>
#include <set>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/apply/scripts.hpp"
#include "core/group/group.hpp"
#include "core/order/order.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
using plan_detail::indexes;

constexpr std::uint32_t random_changes = 400;

bool bare_test(const ChangedFile& file) {
  return file.test && file.diff.hunks.empty() && !plan_detail::deleted(file.diff);
}

std::vector<Change> random_change(Chance& chance) {
  const std::vector<std::string> folders{"a/", "b/", "tests/", "tests/", "db/migrations/"};
  const std::vector<std::string> ends{".py", ".py", ".py", ".json", ".png"};
  const std::vector<std::string> lines{"+red_one", "+red_one blue_two", "-blue_two", "+green_six"};
  const std::uint32_t count = 2 + chance.below(9);
  std::vector<std::string> paths;
  std::vector<std::uint32_t> kinds;
  for (const std::uint32_t at : indexes(count)) {
    paths.push_back(folders[chance.below(folders.size())] + "f" + std::to_string(at) +
                    ends[chance.below(ends.size())]);
    kinds.push_back(chance.below(5));
  }
  std::vector<Change> files;
  for (const std::uint32_t at : indexes(count)) {
    Change file = Change(paths[at]);
    file.binary(paths[at].ends_with(".png"));
    if (kinds[at] == 0) {
      file.new_mode("");
    } else if (kinds[at] == 1) {
      file.old_mode("");
    }
    if (!chance.one_in(3)) {
      file.hunk(1, 1, {lines[chance.below(lines.size())]});
    }
    for (const std::uint32_t to : indexes(count)) {
      if (to != at && chance.one_in(6)) {
        file.uses({paths[to]}).used({paths[to]});
      }
    }
    files.push_back(file);
  }
  for (const std::uint32_t at : indexes(count)) {
    const std::uint32_t to = chance.below(count);
    if (kinds[to] != 0 && bare_test(files[at])) {
      files[at].beside(paths[to]);
    }
  }
  return files;
}

std::vector<std::uint32_t> commits_of(const std::vector<Change>& changes) {
  const Plan planned = plan(changes);
  const std::vector<Slot> slots = slots_of(files_of(changes));
  std::vector<std::uint32_t> commits(changes.size());
  for (const std::uint32_t at : indexes(slots.size())) {
    commits[slots[at].file] = planned.spots[at].front().commit;
  }
  return commits;
}
}

TEST_CASE("the rules of a phase can answer in any order and give the same plan") {
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<Change> changes = random_change(chance);
    const std::vector<ChangedFile> files = files_of(changes);
    plan_detail::Wants wants =
        plan_detail::wants_of(files, changed_words(files, {}), links_of(changes));
    const std::vector<std::uint32_t> expected = plan_detail::commit_numbers(files, wants);
    for ([[maybe_unused]] const std::uint32_t turn : indexes(5)) {
      std::ranges::shuffle(wants.together, chance.random);
      for (std::vector<std::uint32_t>& waits : wants.waits | std::views::join) {
        std::ranges::shuffle(waits, chance.random);
      }
      CHECK(plan_detail::commit_numbers(files, wants) == expected);
    }
  }
}

TEST_CASE("files that two rules tie together share a commit with a file in a loop with them") {
  const std::vector<ChangedFile> files = files_of({Change("a.py"), Change("b.py"), Change("c.py"),
                                                   Change("d.py"), Change("e.py"), Change("f.py")});
  plan_detail::Graph waits(files.size());
  waits[2].push_back(4);
  waits[4].push_back(0);
  const plan_detail::Wants wants{.together = {{0, 1, 1, 1, 4, 5}, {0, 1, 2, 0, 4, 5}},
                                 .waits = {waits}};
  CHECK(plan_detail::commit_numbers(files, wants) == std::vector<std::uint32_t>{0, 0, 0, 0, 0, 1});
}

TEST_CASE("every hunk of a random change is in one commit, and every commit holds one") {
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<Change> changes = random_change(chance);
    const Plan planned = plan(changes);
    std::set<std::uint32_t> held;
    for (const std::vector<Spot>& spots : planned.spots) {
      REQUIRE(spots.size() == 1);
      CHECK(spots.front().held == Held::commit);
      held.insert(spots.front().commit);
    }
    CHECK(planned.spots.size() == slots_of(files_of(changes)).size());
    CHECK(held.size() == planned.commits.size());
    CHECK(std::ranges::max(held) + 1 == planned.commits.size());
  }
}

TEST_CASE("no file of a random change comes before what it waits for, unless it migrates") {
  std::uint32_t apart{};
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<Change> changes = random_change(chance);
    const std::vector<ChangedFile> files = files_of(changes);
    const std::vector<std::uint32_t> commits = commits_of(changes);
    const plan_detail::Graph waits = order_detail::all_of(links_of(changes).waits);
    std::set<std::uint32_t> migrates;
    for (const std::uint32_t at : indexes(files.size())) {
      if (plan_detail::migration(files[at]) && !plan_detail::deleted(files[at].diff)) {
        migrates.insert(commits[at]);
      }
    }
    for (const std::uint32_t at : indexes(files.size())) {
      for (const std::uint32_t to : waits[at]) {
        apart += commits[to] < commits[at] ? 1U : 0U;
        CHECK((commits[to] <= commits[at] || migrates.contains(commits[at])));
      }
    }
  }
  CHECK(apart > 0);
}

TEST_CASE("a moved test is in the commit of its file, unless a commit between needs one of them") {
  std::uint32_t moved{};
  std::uint32_t apart{};
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<Change> changes = random_change(chance);
    const std::vector<std::uint32_t> commits = commits_of(changes);
    const std::vector<ChangedFile> files = files_of(changes);
    const Links links = links_of(changes);
    const auto needed_before = [&](std::uint32_t file, std::uint32_t commit) {
      return std::ranges::any_of(indexes(files.size()), [&](std::uint32_t user) {
        return commits[user] < commit && std::ranges::contains(links.waits[0][user], file) &&
               (plan_detail::added(files[file].diff) || plan_detail::deleted(files[user].diff));
      });
    };
    for (const std::uint32_t at : indexes(files.size())) {
      const std::uint32_t file = links.beside[at];
      moved += file != at ? 1U : 0U;
      const bool test_first = commits[at] < commits[file];
      apart += commits[at] != commits[file] ? 1U : 0U;
      CHECK((commits[at] == commits[file] ||
             needed_before(test_first ? at : file, commits[test_first ? file : at])));
    }
  }
  CHECK(moved > 20 * apart);
}
}
