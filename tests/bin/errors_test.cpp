#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "corpus.hpp"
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
  const Variables path({{"PATH", joined(path_without_git())}});
  CHECK(pickygit_in(folder.path()) == Ran{2, "", "pickygit: git not found\n"});
}

TEST_CASE("a git older than 2.36 first on PATH is refused, where a script can stand in for git" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const std::string program = git_in(folder.path()).program;
  make_script(folder.path() + "/git", "#!/bin/sh\necho 'git version 2.35.9'\n");
  const Variables path(
      {{"PATH", joined({folder.path(), program.substr(0, program.find_last_of("/\\"))})}});
  CHECK(pickygit_in(folder.path()) ==
        Ran{2, "", "pickygit: git 2.36 or newer is needed, found 2.35.9\n"});
}

TEST_CASE("it refuses outside a repo, in a bare one, and mid merge, rebase, pick or revert") {
  const Folder outside = temp_folder();
  CHECK(pickygit_in(outside.path()) == Ran{2, "", "pickygit: not inside a git repository\n"});
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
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
    const Folder busy = real_tip("cobra", "db3ddb5cf4..c8289c1030");
    write_file(busy.path() + "/.git/" + marker, "");
    CHECK(pickygit_in(busy.path()) == Ran{2, "", "pickygit: " + what + " is in progress\n"});
  }
}

TEST_CASE("unmerged files in the index are refused") {
  const Folder repo = real_conflict();
  CHECK(run_git(repo.path(), {"merge", "--squash", "other"}).status != 0);
  CHECK(pickygit_in(repo.path()) == Ran{2, "", "pickygit: the index has unmerged files\n"});
}

TEST_CASE("a merge or rebase marker it can't read gives the path and the reason") {
  for (const std::string marker : {"MERGE_HEAD", "rebase-merge"}) {
    CAPTURE(marker);
    const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
    const std::string path = repo.path() + "/.git/" + marker;
    link_file(marker, path);
    CHECK(pickygit_in(repo.path()) ==
          Ran{2, "", "pickygit: cannot read .git/" + marker + ": " + stat_error(path) + "\n"});
  }
}

TEST_CASE("a plan.json it can't write gives the path and the system's reason") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  write_file(repo.path() + "/.git/pickygit/plan.json/keep", "x");
  const std::string prefix = "pickygit: cannot write .git/pickygit/plan.json: ";
  const Ran ran = pickygit_in(repo.path());
  CHECK(ran.status == 2);
  CHECK(ran.out == "");
  CHECK(ran.err.starts_with(prefix));
  CHECK(ran.err.size() > prefix.size() + 1);
  CHECK(ran.err.find('\n') == ran.err.size() - 1);
}

TEST_CASE("a pickygit folder or files.index it can't write gives the path and the reason") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string pickygit = folder.path() + "/.git/pickygit";
  write_file(pickygit, "");
  CHECK(pickygit_in(folder.path()) ==
        Ran{2, "", "pickygit: cannot write .git/pickygit: " + directory_error(pickygit) + "\n"});
  const Folder index = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string files_index = index.path() + "/.git/pickygit/files.index";
  write_file(files_index + "/keep", "");
  CHECK(pickygit_in(index.path()) ==
        Ran{2, "",
            "pickygit: cannot write .git/pickygit/files.index: " +
                copy_error(index.path() + "/.git/index", files_index) + "\n"});
}

TEST_CASE("extra arguments, --help or a later command print the usage and plan nothing") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::vector<std::vector<std::string>> calls{{"--version", "extra"}, {"--help"}, {"show"}};
  for (const std::vector<std::string>& args : calls) {
    CAPTURE(args);
    CHECK(pickygit_in(repo.path(), args) == Ran{2, "", "usage: pickygit [--version]\n"});
  }
  CHECK(!path_exists(repo.path() + "/.git/pickygit"));
}

TEST_CASE("a changed path that isn't utf-8 is refused, where the file system can hold one" *
          doctest::skip(!holds_non_utf8_names())) {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  write_file(repo.path() + "/caf" + '\xFF' + "e.txt", "x\n");
  CHECK(pickygit_in(repo.path()) == Ran{2, "", "pickygit: path is not UTF-8: caf\\xFFe.txt\n"});
}
}
