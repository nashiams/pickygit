#include <doctest/doctest.h>

#include <string>

#include "core/base.hpp"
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
  const Folder folder = fixture("states/basic");
  const Repo top = repo_in(folder.path());
  const Repo sub = repo_in(folder.path() + "/sub");
  CHECK(top.git_dir == ".git");
  CHECK(sub.git.folder == top.git.folder);
  CHECK(sub.git_dir == top.git.folder + "/.git");
  CHECK(sub.git.program == top.git.program);
  CHECK(run_git(top.git.folder, {"rev-parse", "--show-prefix"}).out == "\n");
}

TEST_CASE("a linked worktree gives its own git dir") {
  const Folder origin = fixture("states/basic");
  const Folder linked = temp_folder();
  CHECK(run_git(origin.path(), {"worktree", "add", "-q", "--detach", linked.path()}).status == 0);
  const std::string top = repo_in(origin.path()).git.folder;
  const std::string name = linked.path().substr(linked.path().find_last_of("/\\") + 1);
  const Repo repo = repo_in(linked.path());
  CHECK(repo.git_dir == top + "/.git/worktrees/" + name);
  CHECK(repo.git.folder + "\n" == run_git(linked.path(), {"rev-parse", "--show-toplevel"}).out);
}

TEST_CASE("a top level whose name holds a newline is read whole") {
  const Folder outside = temp_folder();
  const std::string top = outside.path() + "/a\nb";
  if (posix()) {
    CHECK(run_git(outside.path(), {"init", "-q", top}).status == 0);
    const Repo repo = repo_in(top);
    CHECK(repo.git.folder + "\n" == run_git(top, {"rev-parse", "--show-toplevel"}).out);
    CHECK(repo.git_dir == ".git");
  }
}

TEST_CASE("outside a repository, or inside a git dir, there is no top level") {
  const Folder outside = temp_folder();
  CHECK(refusal(outside.path()) == "not inside a git repository");
  const Folder repo = fixture("states/basic");
  CHECK(refusal(repo.path() + "/.git") ==
        "git rev-parse failed: fatal: this operation must be run in a work tree");
}
}
