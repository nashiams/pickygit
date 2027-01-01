#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/folder/builds.hpp"
#include "git/write/trees.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
std::string state(const std::string& folder) {
  return said(folder, {"for-each-ref"}) + "\n" + said(folder, {"status", "--porcelain", "-b"}) +
         "\n" + said(folder, {"write-tree"}) + "\n" + said(folder, {"rev-parse", "HEAD"});
}
}

TEST_CASE("one folder moves from commit to commit and keeps what a build left") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder cache = temp_folder();
  const Repo repo = repo_of(folder.path());
  const std::string before = state(folder.path());
  const std::string first = said(folder.path(), {"rev-parse", "HEAD~20"});
  const BuildFolder builds = made(repo, cache, first);
  moved(builds, first, repo);
  write_file(builds.path() + "/built", "by a build\n");
  for (const std::string& commit : {said(folder.path(), {"rev-parse", "HEAD~10"}),
                                    said(folder.path(), {"rev-parse", "HEAD"})}) {
    write_file(builds.path() + "/go.mod", "a build wrote this\n");
    moved(made(repo, cache, first), commit, repo);
    CHECK(said(builds.path(), {"rev-parse", "HEAD"}) == commit);
    CHECK(said(builds.path(), {"status", "--porcelain"}) == "?? built");
  }
  CHECK(state(folder.path()) == before);
  CHECK(names_in(cache.path() + "/builds").size() == 1);
}

TEST_CASE("a move leaves what stays the same untouched, so the next build is short") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  const std::string same = builds.path() + "/.gitignore";
  set_file_time(same, 1000);
  const std::int64_t before = file_time(same);
  said(builds.path(), {"update-index", "-q", "--refresh"});
  write_file(builds.path() + "/b/built.o", "by a build\n");
  moved(made(at, cache, repo.first), repo.second, at);
  CHECK(file_text(builds.path() + "/a.txt") == "2\n");
  CHECK(file_time(same) == before);
  CHECK(names_in(builds.path() + "/b") == std::vector<std::string>{"built.o", "c.txt"});
}

TEST_CASE("a file a build changed is written again although git is told to trust its index") {
  const Small repo = small();
  said(repo.folder.path(), {"config", "core.ignoreStat", "true"});
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  write_file(builds.path() + "/a.txt", "by a build\n");
  moved(builds, repo.second, at);
  CHECK(file_text(builds.path() + "/a.txt") == "2\n");
}

TEST_CASE("git's variables of the user's repo never lead a build folder's command there") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  write_file(repo.folder.path() + "/a.txt", "unsaved\n");
  write_file(repo.folder.path() + "/new.txt", "untracked\n");
  const std::string before = state(repo.folder.path());
  {
    const Variables leaked({{"GIT_DIR", repo.folder.path() + "/.git"},
                            {"GIT_WORK_TREE", repo.folder.path()},
                            {"GIT_INDEX_FILE", repo.folder.path() + "/.git/index"}});
    const BuildFolder builds = made(at, cache, repo.first);
    moved(builds, repo.first, at);
    moved(builds, repo.second, at);
    CHECK(ran(builds.park(), at.git.folder) == Ran{0, "", ""});
    CHECK(file_text(builds.path() + "/a.txt") == "2\n");
  }
  CHECK(state(repo.folder.path()) == before);
  CHECK(file_text(repo.folder.path() + "/a.txt") == "unsaved\n");
}

TEST_CASE("a parked folder keeps its files and shows no commit in the user's log") {
  const Folder folder = empty_repo();
  const Folder cache = temp_folder();
  const Repo repo = repo_of(folder.path());
  const std::vector<TreeStep> steps{
      {.removed = {}, .entries = {{.path = "a", .mode = "100644", .id = {}, .text = "x\n"}}}};
  const Result<std::vector<Draft>> drafts = write_trees(repo, std::nullopt, steps);
  REQUIRE(drafts);
  const std::string draft = drafts->front().commit;
  const BuildFolder builds = made(repo, cache, draft);
  moved(builds, draft, repo);
  CHECK(said(folder.path(), {"log", "--all", "--format=%H"}) == draft);
  CHECK(ran(builds.park(), repo.git.folder) == Ran{0, "", ""});
  CHECK(said(folder.path(), {"log", "--all", "--format=%H"}).empty());
  CHECK(said(folder.path(), {"for-each-ref"}).empty());
  CHECK(said(builds.path(), {"symbolic-ref", "HEAD"}) == "refs/heads/pickygit-build");
  CHECK(file_text(builds.path() + "/a") == "x\n");
  moved(made(repo, cache, draft), draft, repo);
  CHECK(said(builds.path(), {"rev-parse", "HEAD"}) == draft);
  CHECK(said(folder.path(), {"for-each-ref"}).empty());
}

TEST_CASE("no hook of the user runs when a folder is made, moves or is parked") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  for (const std::string& hook :
       std::vector<std::string>{"reference-transaction", "post-checkout", "post-index-change"}) {
    make_script(repo.folder.path() + "/.git/hooks/" + hook, "#!/bin/sh\necho ran >&2\nexit 1\n");
  }
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.second, at);
  CHECK(ran(builds.park(), at.git.folder) == Ran{0, "", ""});
  CHECK(builds.park().args ==
        std::vector<std::string>{at.git.program, "-c", "core.fsmonitor=false", "-c",
                                 "maintenance.auto=false", "-c", "core.hooksPath=/dev/null", "-c",
                                 "core.sparseCheckout=false", "-c", "core.ignoreStat=false", "-c",
                                 "submodule.recurse=false", "--git-dir=" + builds.path() + "/.git",
                                 "--work-tree=" + builds.path(), "symbolic-ref", "HEAD",
                                 "refs/heads/pickygit-build"});
}

TEST_CASE("a commit with a submodule can be built while submodule.recurse is on") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const std::string& path = repo.folder.path();
  write_file(path + "/.gitmodules", "[submodule \"sub\"]\n\tpath = sub\n\turl = ./x\n");
  said(path, {"add", "-A"});
  said(path, {"update-index", "--add", "--cacheinfo", "160000," + repo.first + ",sub"});
  said(path, {"commit", "-q", "-m", "with a submodule"});
  const std::string commit = said(path, {"rev-parse", "HEAD"});
  said(path, {"config", "submodule.sub.url", "x"});
  said(path, {"config", "submodule.recurse", "true"});
  const Repo at = repo_of(path);
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  moved(builds, commit, at);
  CHECK(names_in(builds.path()) ==
        std::vector<std::string>{".git", ".gitignore", ".gitmodules", "a.txt", "b", "sub"});
}

TEST_CASE("builds see every file of a sparse checkout, before and after it is widened or ended") {
  const std::vector<std::string> folders{"app", "doc", "lib"};
  const Folder folder = empty_repo();
  const Folder cache = temp_folder();
  for (const std::string& name : folders) {
    write_file(folder.path() + "/" + name + "/file", "1\n");
  }
  committed(folder.path(), "base");
  const Repo repo = repo_of(folder.path());
  const std::vector<std::vector<std::string>> changes{{"set", "app"}, {"add", "lib"}, {"disable"}};
  for (const std::vector<std::string>& change : changes) {
    CAPTURE(change.front());
    std::vector<std::string> args{"sparse-checkout"};
    args.insert(args.end(), change.begin(), change.end());
    said(folder.path(), args);
    write_file(folder.path() + "/app/file", change.front() + "\n");
    const std::string commit = committed(folder.path(), change.front());
    const BuildFolder builds = made(repo, cache, commit);
    moved(builds, commit, repo);
    CHECK(file_text(builds.path() + "/app/file") == change.front() + "\n");
    for (const std::string& name : folders) {
      CHECK(path_exists(builds.path() + "/" + name + "/file"));
    }
  }
}

TEST_CASE("each worktree has a folder of its own, the same one from any subfolder") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Folder second_cache = temp_folder();
  const Folder linked = temp_folder();
  said(repo.folder.path(), {"worktree", "add", "-q", "--detach", linked.path()});
  const Repo at = repo_of(repo.folder.path());
  const std::string path = made(at, cache, repo.first).path();
  const std::string id = said(repo.folder.path(), {"hash-object", "--stdin"},
                              at.git.folder + "/.git/\n" + cache.path() + "/builds");
  CHECK(path == utf8_text(native(cache.path())) + "/builds/" + id.substr(0, 12));
  CHECK(made(repo_of(repo.folder.path() + "/b"), cache, repo.first).path() == path);
  CHECK(made(repo_of(linked.path()), cache, repo.first).path() != path);
  moved(made(at, second_cache, repo.first), repo.first, at);
  moved(made(at, cache, repo.first), repo.second, at);
  CHECK(names_in(repo.folder.path() + "/.git/worktrees").size() == 4);
}
}
