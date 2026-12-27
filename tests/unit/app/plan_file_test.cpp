#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/plan.hpp"
#include "core/base.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "planned.hpp"

namespace pickygit {
namespace {
std::optional<SavedPlan> saved_in(const std::string& folder, const Planned& planned) {
  return read_plan_json(file_text(folder + "/.git/pickygit/plan.json"), planned.files);
}

SavedPlan reversed(const Planned& planned) {
  SavedPlan saved{.base = planned.base, .tree = planned.tree, .plan = planned.plan};
  std::ranges::reverse(saved.plan.commits);
  for (Spot& spot : saved.plan.spots) {
    spot.commit = static_cast<std::uint32_t>(planned.plan.commits.size()) - 1 - spot.commit;
  }
  return saved;
}

void save(const std::string& folder, const Planned& planned, const SavedPlan& saved) {
  write_file(folder + "/.git/pickygit/plan.json", write_plan_json(planned.files, saved));
}
}

TEST_CASE("the plan is kept in plan.json, with no temp file left and git status unchanged") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const std::string status = run_git(repo.path(), {"status", "--porcelain"}).out;
  const Planned planned = planned_in(repo.path());
  const std::string bytes = file_text(repo.path() + "/.git/pickygit/plan.json");
  CHECK(bytes == write_plan_json(
                     planned.files,
                     SavedPlan{.base = planned.base, .tree = planned.tree, .plan = planned.plan}));
  CHECK(bytes.ends_with('\n'));
  CHECK(bytes.find('\n') == bytes.size() - 1);
  CHECK(bytes.find('\r') == std::string::npos);
  CHECK(saved_in(repo.path(), planned) ==
        SavedPlan{.base = planned.base, .tree = planned.tree, .plan = planned.plan});
  CHECK(names_in(repo.path() + "/.git/pickygit") ==
        std::vector<std::string>{"files.index", "files.index.log", "plan.json"});
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == status);
}

TEST_CASE("a saved plan for the same base and tree is returned as saved") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Planned planned = planned_in(repo.path());
  const SavedPlan saved = reversed(planned);
  REQUIRE(saved.plan != planned.plan);
  save(repo.path(), planned, saved);
  CHECK(planned_in(repo.path()).plan == saved.plan);
  SavedPlan other_base = saved;
  other_base.base = std::string(40, '0');
  save(repo.path(), planned, other_base);
  CHECK(planned_in(repo.path()).plan == planned.plan);
  SavedPlan other_tree = saved;
  other_tree.tree = std::string(40, '0');
  save(repo.path(), planned, other_tree);
  CHECK(planned_in(repo.path()).plan == planned.plan);
}

TEST_CASE("a change to a working file plans again and replaces the saved plan") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Planned planned = planned_in(repo.path());
  save(repo.path(), planned, reversed(planned));
  constexpr std::string_view call = R"go(fmt.Fprintf(buf, "::\n\n  %s\n\n", cmd.UseLine()))go";
  const std::string path = repo.path() + "/doc/rest_docs.go";
  std::string text = file_text(path);
  REQUIRE(text.find(call) != std::string::npos);
  write_file(path, text.insert(text.find(call) + call.size() - 1, ", 0"));
  const Planned again = planned_in(repo.path());
  CHECK(again.base == planned.base);
  CHECK(again.tree != planned.tree);
  CHECK(again.plan == planned.plan);
  CHECK(saved_in(repo.path(), again) ==
        SavedPlan{.base = again.base, .tree = again.tree, .plan = again.plan});
}

TEST_CASE("a corrupt plan.json is replaced") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const Planned planned = planned_in(repo.path());
  write_file(repo.path() + "/.git/pickygit/plan.json", "{");
  CHECK(planned_in(repo.path()).plan == planned.plan);
  CHECK(saved_in(repo.path(), planned) ==
        SavedPlan{.base = planned.base, .tree = planned.tree, .plan = planned.plan});
}

TEST_CASE("a plan.json or temp file that can't be written gives the path and the system's reason") {
  constexpr std::string_view prefix = "cannot write .git/pickygit/plan.json: ";
  for (const std::string name : {"plan.json", "plan.json.tmp"}) {
    CAPTURE(name);
    const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
    write_file(repo.path() + "/.git/pickygit/" + name + "/keep", "x");
    const std::string message = usage_error(plan_uncommitted(repo.path()));
    CHECK(message.starts_with(prefix));
    CHECK(message.substr(prefix.size()) != "");
    CHECK(names_in(repo.path() + "/.git/pickygit") ==
          std::vector<std::string>{"files.index", "files.index.log", name});
  }
}

TEST_CASE("from a subfolder, the message names the git dir as git prints it there") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  write_file(repo.path() + "/.git/pickygit/plan.json/keep", "x");
  const std::string folder = repo.path() + "/src";
  const std::string git_dir = run_git(folder, {"rev-parse", "--git-dir"}).out;
  REQUIRE(git_dir.ends_with("/.git\n"));
  REQUIRE(git_dir != ".git\n");
  const std::string prefix =
      "cannot write " + git_dir.substr(0, git_dir.size() - 1) + "/pickygit/plan.json: ";
  const std::string message = usage_error(plan_uncommitted(folder));
  CHECK(message.starts_with(prefix));
  CHECK(message.substr(prefix.size()) != "");
}
}
