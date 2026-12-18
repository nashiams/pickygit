#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
namespace {
Ran pickygit_in(const std::string& folder, const std::vector<std::string>& args = {}) {
  std::vector<std::string> command{programs().pickygit};
  command.insert(command.end(), args.begin(), args.end());
  return run_program(command, folder);
}
}

TEST_CASE("with no git on PATH, pickygit says so") {
  const Folder folder = temp_folder();
  const PathVariable path(path_without_git());
  CHECK(pickygit_in(folder.path()) == Ran{2, "", "pickygit: git not found\n"});
}

TEST_CASE("it refuses outside a repo, in a bare one, and mid merge, rebase, pick or revert") {
  const Folder outside = temp_folder();
  CHECK(pickygit_in(outside.path()) == Ran{2, "", "pickygit: not inside a git repository\n"});
  const Folder repo = fixture("states/basic");
  const Folder bare = temp_folder();
  CHECK(run_git(repo.path(), {"clone", "-q", "--bare", repo.path(), bare.path()}).status == 0);
  CHECK(pickygit_in(bare.path()) == Ran{2, "", "pickygit: the repository is bare\n"});
  const std::vector<std::pair<std::string, std::string>> markers{
      {"MERGE_HEAD", "a merge"},
      {"rebase-merge/done", "a rebase"},
      {"CHERRY_PICK_HEAD", "a cherry-pick"},
      {"REVERT_HEAD", "a revert"}};
  for (const auto& [marker, what] : markers) {
    CAPTURE(marker);
    const Folder busy = fixture("states/basic");
    write_file(busy.path() + "/.git/" + marker, "");
    CHECK(pickygit_in(busy.path()) == Ran{2, "", "pickygit: " + what + " is in progress\n"});
  }
}

TEST_CASE("a plan.json it can't write gives the path and the system's reason") {
  const Folder repo = fixture("states/basic");
  write_file(repo.path() + "/.git/pickygit/plan.json/keep", "x");
  const std::string prefix = "pickygit: cannot write .git/pickygit/plan.json: ";
  const Ran ran = pickygit_in(repo.path());
  CHECK(ran.status == 2);
  CHECK(ran.out == "");
  CHECK(ran.err.starts_with(prefix));
  CHECK(ran.err.size() > prefix.size() + 1);
  CHECK(ran.err.find('\n') == ran.err.size() - 1);
}

TEST_CASE("extra arguments, --help or a later command print the usage and plan nothing") {
  const Folder repo = fixture("states/basic");
  const std::vector<std::vector<std::string>> calls{{"--version", "extra"}, {"--help"}, {"show"}};
  for (const std::vector<std::string>& args : calls) {
    CAPTURE(args);
    CHECK(pickygit_in(repo.path(), args) == Ran{2, "", "usage: pickygit [--version]\n"});
  }
  CHECK(!path_exists(repo.path() + "/.git/pickygit"));
}

TEST_CASE("a changed path that isn't utf-8 is refused, where the file system can hold one") {
  if (!holds_non_utf8_names()) {
    return;
  }
  const Folder repo = fixture("states/basic");
  write_file(repo.path() + "/caf" + '\xFF' + "e.txt", "x\n");
  CHECK(pickygit_in(repo.path()) == Ran{2, "", "pickygit: path is not UTF-8: caf\\xFFe.txt\n"});
}
}
