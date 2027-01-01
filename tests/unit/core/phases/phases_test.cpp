#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <random>
#include <ranges>
#include <span>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/apply/scripts.hpp"
#include "core/order/order.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
using plan_detail::indexes;

constexpr std::uint32_t random_changes = 400;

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
    plan_detail::Wants wants = plan_detail::wants_of(files, {});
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
}
