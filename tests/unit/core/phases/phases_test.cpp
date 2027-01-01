#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <random>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <utility>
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
using Steps = std::set<std::pair<std::uint32_t, std::uint32_t>>;

constexpr std::uint32_t random_changes = 400;

struct Ask {
  std::uint32_t from{};
  std::uint32_t to{};
  bool kept{};
};

std::vector<ChangedFile> random_change(Chance& chance) {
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
  std::vector<ChangedFile> files;
  for (const std::uint32_t at : indexes(count)) {
    Change file = Change(paths[at]);
    file.code(paths[at].ends_with(".py")).binary(paths[at].ends_with(".png"));
    if (kinds[at] == 0) {
      file.new_mode("");
    } else if (kinds[at] == 1) {
      file.old_mode("");
    }
    if (!chance.one_in(3)) {
      file.hunk(1, 1, {lines[chance.below(lines.size())]});
    }
    for (const std::uint32_t to : indexes(count)) {
      if (to != at && paths[at].ends_with(".py") && chance.one_in(4)) {
        const bool now = kinds[at] != 0 && kinds[to] != 0;
        if (now) {
          file.uses({paths[to]});
        }
        if (kinds[at] != 1 && kinds[to] != 1 && (!now || chance.one_in(2))) {
          file.used({paths[to]});
        }
      }
    }
    files.push_back(file);
  }
  return files;
}

std::vector<std::uint32_t> commits_of(std::span<const ChangedFile> files) {
  const Plan planned = plan(files);
  const std::vector<Slot> slots = slots_of(files);
  std::vector<std::uint32_t> commits(files.size());
  for (const std::uint32_t at : indexes(slots.size())) {
    commits[slots[at].file] = planned.spots[at].front().commit;
  }
  return commits;
}

std::set<std::string> named(const std::vector<Import>& imports) {
  std::set<std::string> names;
  for (const Import& import : imports) {
    names.insert(import.front().text);
  }
  return names;
}

std::vector<Ask> asked(std::span<const ChangedFile> files) {
  std::map<std::string, std::uint32_t> index;
  for (const std::uint32_t at : indexes(files.size())) {
    index[files[at].diff.new_path] = at;
  }
  std::vector<Ask> asks;
  for (const std::uint32_t at : indexes(files.size())) {
    const std::set<std::string> before = named(files[at].old_imports);
    for (const std::string& name : named(files[at].imports)) {
      asks.push_back(Ask{.from = at, .to = index[name], .kept = before.contains(name)});
    }
    for (const std::string& name : before) {
      if (plan_detail::deleted(files[index[name]].diff)) {
        asks.push_back(Ask{.from = index[name], .to = at});
      }
    }
  }
  return asks;
}

Steps reached(std::span<const Ask> asks, std::span<const std::uint32_t> commits) {
  Steps steps;
  for (const Ask& ask : asks) {
    steps.emplace(commits[ask.from], commits[ask.to]);
  }
  for (const std::uint32_t by : indexes(commits.size())) {
    for (const std::uint32_t from : indexes(commits.size())) {
      for (const std::uint32_t to : indexes(commits.size())) {
        if (steps.contains({from, by}) && steps.contains({by, to})) {
          steps.emplace(from, to);
        }
      }
    }
  }
  return steps;
}

bool runs_migration(const ChangedFile& file) {
  return plan_detail::place_of(file) == plan_detail::Place::last &&
         !plan_detail::deleted(file.diff);
}

std::vector<ChangedFile> with_shared_nodes(std::vector<ChangedFile> files, Chance& chance) {
  for (ChangedFile& file : files) {
    if (!plan_detail::deleted(file.diff) && chance.one_in(2)) {
      file.imports.push_back({Candidate{.match = Match::suffix, .text = "u.py"}});
    }
    if (!plan_detail::added(file.diff) && chance.one_in(2)) {
      file.old_imports.push_back({Candidate{.match = Match::suffix, .text = "v.py"}});
    }
  }
  const std::vector<std::string> folders{"c/", "d/"};
  for (const std::string& folder : folders) {
    files.push_back(Change(folder + "u.py"));
    files.push_back(deleted(folder + "v.py"));
  }
  return files;
}

std::vector<std::uint32_t> numbers_of(std::span<const ChangedFile> files,
                                      const plan_detail::Wants& wants) {
  std::vector<std::uint32_t> numbers = plan_detail::commit_numbers(files, wants);
  numbers.resize(files.size());
  return numbers;
}
}

TEST_CASE("the rules of a phase can answer in any order and give the same plan") {
  std::uint32_t shared{};
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<ChangedFile> files = with_shared_nodes(random_change(chance), chance);
    plan_detail::Wants wants =
        plan_detail::wants_of(files, changed_words(files, {}), links_of(files));
    const std::vector<std::uint32_t> expected = numbers_of(files, wants);
    auto rules = order_detail::rules_of(files);
    shared += std::ranges::all_of(
                  rules, [&](const Links& rule) { return rule.firm.size() > files.size(); })
                  ? 1U
                  : 0U;
    for ([[maybe_unused]] const std::uint32_t turn : indexes(5)) {
      std::ranges::shuffle(wants.together, chance.random);
      std::ranges::shuffle(rules, chance.random);
      wants.links = order_detail::joined(rules, files.size());
      CHECK(numbers_of(files, wants) == expected);
    }
  }
  CHECK(shared > 0);
}

TEST_CASE("a new rule with a shared node of its own puts no two files in one commit") {
  const std::vector<ChangedFile> files{
      Change("gen/g1.py"), Change("gen/g2.py"),
      Change("a/out.py"),  Change("b/user.py").uses({"a/out.py"}).used_tails({"d.py"}),
      deleted("a/1/d.py"), deleted("a/2/d.py")};
  Links made_up{.firm = plan_detail::Graph(files.size() + 1), .yields = {}, .imported = {}};
  made_up.firm[2] = {6};
  made_up.firm[6] = {0, 1};
  std::vector<Links> rules{made_up};
  std::ranges::copy(order_detail::rules_of(files), std::back_inserter(rules));
  Chance chance{std::mt19937{1}};
  for ([[maybe_unused]] const std::uint32_t turn : indexes(20)) {
    std::ranges::shuffle(rules, chance.random);
    const plan_detail::Wants wants{.together = {},
                                   .links = order_detail::joined(rules, files.size())};
    CHECK(wants.links.firm.size() == files.size() + 2);
    CHECK(numbers_of(files, wants) == plan_detail::index_list(files.size()));
  }
}

TEST_CASE("a shared node keeps its own number when a rule names it only as yielding or imported") {
  const plan_detail::Graph one{{2}, {}, {1}};
  const std::vector<Links> rules{Links{.firm = {}, .yields = one, .imported = {}},
                                 Links{.firm = {}, .yields = {}, .imported = one},
                                 Links{.firm = one, .yields = {}, .imported = {}}};
  const Links all = order_detail::joined(rules, 2);
  CHECK(all.yields[0] == std::vector<std::uint32_t>{2});
  CHECK(all.imported[0] == std::vector<std::uint32_t>{3});
  CHECK(all.firm[0] == std::vector<std::uint32_t>{4});
  CHECK(all.firm.size() == 5);
}

TEST_CASE("every hunk of a random change is in one commit, and every commit holds one") {
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<ChangedFile> files = random_change(chance);
    const Plan planned = plan(files);
    std::set<std::uint32_t> held;
    for (const std::vector<Spot>& spots : planned.spots) {
      REQUIRE(spots.size() == 1);
      CHECK(spots.front().held == Held::commit);
      held.insert(spots.front().commit);
    }
    CHECK(planned.spots.size() == slots_of(files).size());
    CHECK(held.size() == planned.commits.size());
    CHECK(std::ranges::max(held) + 1 == planned.commits.size());
  }
}

TEST_CASE("no file of a random change comes before what it waits for, except in a loop") {
  std::uint32_t loops{};
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<ChangedFile> files = random_change(chance);
    const std::vector<std::uint32_t> commits = commits_of(files);
    const std::vector<Ask> asks = asked(files);
    const Steps steps = reached(asks, commits);
    std::set<std::uint32_t> migrates;
    for (const std::uint32_t at : indexes(files.size())) {
      if (runs_migration(files[at])) {
        migrates.insert(commits[at]);
      }
    }
    for (const Ask& ask : asks) {
      const std::uint32_t from = commits[ask.from];
      const std::uint32_t to = commits[ask.to];
      const bool loop = ask.kept && steps.contains({to, from});
      loops += to > from && loop ? 1U : 0U;
      CHECK((to <= from || loop || migrates.contains(from)));
    }
  }
  CHECK(loops > 0);
}

TEST_CASE("a test of a random change with no changed lines goes with the last file it imports") {
  std::uint32_t joined{};
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<ChangedFile> files = random_change(chance);
    const std::vector<std::uint32_t> commits = commits_of(files);
    std::map<std::uint32_t, std::uint32_t> last;
    std::set<std::uint32_t> kept;
    for (const Ask& ask : asked(files)) {
      const ChangedFile& file = files[ask.from];
      if (plan_detail::is_test(file) && file.diff.hunks.empty() &&
          !plan_detail::deleted(file.diff)) {
        last[ask.from] = std::max(last[ask.from], commits[ask.to]);
        if (ask.kept) {
          kept.insert(ask.from);
        }
      }
    }
    for (const auto& [test, commit] : last) {
      if (!kept.contains(test)) {
        ++joined;
        CHECK(commits[test] == commit);
      }
    }
  }
  CHECK(joined > 0);
}

TEST_CASE("a test of a random change with no changed lines is in no commit of strangers") {
  std::uint32_t looped{};
  for (const std::uint32_t seed : indexes(random_changes)) {
    CAPTURE(seed);
    Chance chance{std::mt19937{seed}};
    const std::vector<ChangedFile> files = random_change(chance);
    const std::vector<std::uint32_t> commits = commits_of(files);
    std::map<std::uint32_t, std::set<std::uint32_t>> near;
    std::set<std::uint32_t> kept;
    std::set<std::uint32_t> chained;
    for (const Ask& ask : asked(files)) {
      near[ask.from].insert(commits[ask.to]);
      near[ask.to].insert(commits[ask.from]);
      if (ask.kept) {
        kept.insert(ask.from);
      }
      if (plan_detail::is_test(files[ask.from]) && plan_detail::is_test(files[ask.to])) {
        chained.insert({ask.from, ask.to});
      }
    }
    for (const std::uint32_t test : kept) {
      if (plan_detail::is_test(files[test]) && files[test].diff.hunks.empty() &&
          !chained.contains(test)) {
        ++looped;
        CHECK(near[test].contains(commits[test]));
      }
    }
  }
  CHECK(looped > 0);
}
}
