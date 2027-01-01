#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
Repo repo_in(const std::string& folder) {
  const Result<Repo> repo = find_repo(git_in(folder));
  CHECK(repo);
  return repo.value_or(Repo{});
}

std::string refusal(const std::string& folder) { return usage_error(find_repo(git_in(folder))); }
}

TEST_CASE("a subfolder gives the same top level, and the git dir as an absolute path") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo top = repo_in(folder.path());
  const Repo sub = repo_in(folder.path() + "/doc");
  CHECK(top.git_dir == ".git");
  CHECK(sub.git.folder == top.git.folder);
  CHECK(sub.git_dir == top.git.folder + "/.git");
  CHECK(sub.git.program == top.git.program);
  CHECK(run_git(top.git.folder, {"rev-parse", "--show-prefix"}).out == "\n");
}

TEST_CASE("a linked worktree gives its own git dir") {
  const Folder origin = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder linked = temp_folder();
  CHECK(run_git(origin.path(), {"worktree", "add", "-q", "--detach", linked.path()}).status == 0);
  const std::string top = repo_in(origin.path()).git.folder;
  const std::string name = linked.path().substr(linked.path().find_last_of("/\\") + 1);
  const Repo repo = repo_in(linked.path());
  CHECK(repo.git_dir == top + "/.git/worktrees/" + name);
  CHECK(repo.git.folder + "\n" == run_git(linked.path(), {"rev-parse", "--show-toplevel"}).out);
}

TEST_CASE("a top level whose name holds a newline is read whole" * doctest::skip(!posix())) {
  const Folder outside = temp_folder();
  const std::string top = outside.path() + "/a\nb";
  CHECK(run_git(outside.path(), {"init", "-q", top}).status == 0);
  const Repo repo = repo_in(top);
  CHECK(repo.git.folder + "\n" == run_git(top, {"rev-parse", "--show-toplevel"}).out);
  CHECK(repo.git_dir == ".git");
  write_file(top + "/sub/file", "");
  CHECK(repo_in(top + "/sub").git_dir == repo.git.folder + "/.git");
}

TEST_CASE("outside a repository, or inside a git dir, there is no top level") {
  const Folder outside = temp_folder();
  CHECK(refusal(outside.path()) == "not inside a git repository");
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(refusal(repo.path() + "/.git") ==
        "git rev-parse failed: fatal: this operation must be run in a work tree");
}

TEST_CASE("a repository git calls somebody else's is refused with git's line, bare or not") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder bare = temp_folder();
  CHECK(run_git(repo.path(), {"clone", "-q", "--bare", repo.path(), bare.path()}).status == 0);
  const Variables owner({{"GIT_TEST_ASSUME_DIFFERENT_OWNER", "1"},
                         {"GIT_CONFIG_NOSYSTEM", "1"},
                         {"GIT_CONFIG_GLOBAL", bare.path() + "/none"}});
  for (const std::string& folder : {repo.path(), bare.path()}) {
    const std::string line = run_git(folder, {"rev-parse", "--git-dir"}).err;
    CHECK(refusal(folder) == "git rev-parse failed: " + line.substr(0, line.find('\n')));
  }
}

TEST_CASE("a bare repository is refused") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder bare = temp_folder();
  CHECK(run_git(repo.path(), {"clone", "-q", "--bare", repo.path(), bare.path()}).status == 0);
  CHECK(refusal(bare.path()) == "the repository is bare");
}

TEST_CASE("an unfinished merge, rebase, cherry-pick or revert, or unmerged files, are refused") {
  using Steps = std::vector<std::vector<std::string>>;
  const std::vector<std::pair<Steps, std::string>> states{
      {{{"merge", "other"}}, "a merge is in progress"},
      {{{"rebase", "--onto", "main", "other~1", "other"}}, "a rebase is in progress"},
      {{{"rebase", "--apply", "--onto", "main", "other~1", "other"}}, "a rebase is in progress"},
      {{{"cherry-pick", "other"}}, "a cherry-pick is in progress"},
      {{{"revert", "--no-edit", "other"}}, "a revert is in progress"},
      {{{"checkout", "other", "--", "src/hono.js"},
        {"stash", "-q"},
        {"checkout", "-q", "cea29c708737d0b57a660d4b04ae081d97047655"},
        {"stash", "pop"}},
       "the index has unmerged files"},
      {{{"merge", "--squash", "other"}}, "the index has unmerged files"},
  };
  for (const auto& [steps, message] : states) {
    INFO(message);
    const Folder repo = real_conflict();
    for (std::size_t at = 0; at < steps.size(); ++at) {
      CHECK((run_git(repo.path(), steps[at]).status == 0) == (at + 1 < steps.size()));
    }
    CHECK(refusal(repo.path()) == message);
  }
}

TEST_CASE("the markers are checked in order: merge, rebase, cherry-pick, revert") {
  for (const std::string& rebase :
       {std::string("rebase-merge/done"), std::string("rebase-apply/rebasing")}) {
    INFO(rebase);
    const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
    const std::vector<std::pair<std::string, std::string>> steps{
        {"REVERT_HEAD", "a revert is in progress"},
        {"CHERRY_PICK_HEAD", "a cherry-pick is in progress"},
        {rebase, "a rebase is in progress"},
        {"MERGE_HEAD", "a merge is in progress"}};
    for (const auto& [marker, message] : steps) {
      write_file(repo.path() + "/.git/" + marker, "");
      CHECK(refusal(repo.path()) == message);
    }
  }
}

TEST_CASE("a merge in a linked worktree is refused there and not in the main worktree") {
  const Folder origin = real_conflict();
  const Folder linked = temp_folder();
  CHECK(run_git(origin.path(), {"worktree", "add", "-q", "--detach", linked.path()}).status == 0);
  CHECK(run_git(linked.path(), {"merge", "other"}).status != 0);
  CHECK(refusal(linked.path()) == "a merge is in progress");
  CHECK(repo_in(origin.path()).git_dir == ".git");
}

TEST_CASE("a marker that cannot be read stops the run, from the top level or a subfolder") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string marker = repo.path() + "/.git/REVERT_HEAD";
  link_file("REVERT_HEAD", marker);
  CHECK(refusal(repo.path()) == "cannot read .git/REVERT_HEAD: " + stat_error(marker));
  const std::string git_dir = run_git(repo.path() + "/doc", {"rev-parse", "--git-dir"}).out;
  CHECK(git_dir != ".git\n");
  CHECK(refusal(repo.path() + "/doc") == "cannot read " + git_dir.substr(0, git_dir.size() - 1) +
                                             "/REVERT_HEAD: " + stat_error(marker));
}

TEST_CASE("a stopped git am is refused, with or without unmerged files") {
  const Folder three = real_conflict();
  const std::string patch = run_git(three.path(), {"format-patch", "-1", "--stdout", "other"}).out;
  CHECK(run_git(three.path(), {"am", "-3"}, patch).status != 0);
  CHECK(refusal(three.path()) == "a git am is in progress");
  const Folder plain = real_conflict();
  CHECK(run_git(plain.path(), {"am"}, patch).status != 0);
  CHECK(refusal(plain.path()) == "a git am is in progress");
  CHECK(run_git(plain.path(), {"am", "--abort"}).status == 0);
  CHECK(repo_in(plain.path()).git_dir == ".git");
}

TEST_CASE("a bisect is refused until it is reset") {
  const Folder repo = real_conflict();
  CHECK(run_git(repo.path(), {"bisect", "start", "HEAD", "HEAD~4"}).status == 0);
  CHECK(refusal(repo.path()) == "a bisect is in progress");
  CHECK(run_git(repo.path(), {"bisect", "reset"}).status == 0);
  CHECK(repo_in(repo.path()).git_dir == ".git");
}

TEST_CASE("a clean repo with untracked files passes") {
  const Folder repo = real_change("cobra", "178edbb247..5b2b9e9f61");
  CHECK(run_git(repo.path(), {"checkout", "-q", "--", "."}).status == 0);
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == "?? MAINTAINERS\n");
  CHECK(repo_in(repo.path()).git_dir == ".git");
}
}
