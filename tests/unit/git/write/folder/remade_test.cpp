#include <doctest/doctest.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/folder/builds.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
const std::vector<std::string> only_second{".git", ".gitignore", "a.txt", "b"};
}

TEST_CASE("a folder is made again when it, its link or git's record of it is gone") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const std::string path = made(at, cache, repo.first).path();
  const std::string records = repo.folder.path() + "/.git/worktrees";
  const std::string aside = cache.path() + "/aside";
  const std::vector<std::string> gone{path, path + "/.git", records};
  for (const std::string& part : gone) {
    CAPTURE(part);
    moved(made(at, cache, repo.first), repo.first, at);
    write_file(path + "/left.o", "left\n");
    move_file(part, aside + std::to_string(std::ranges::find(gone, part) - gone.begin()));
    const BuildFolder again = made(at, cache, repo.first);
    CHECK(again.path() == path);
    moved(again, repo.second, at);
    CHECK(names_in(path) == only_second);
    CHECK(names_in(records).size() == 1);
  }
}

TEST_CASE("a folder whose making was killed is made again, and the user's git works") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  const std::string record = record_of(builds, at);
  int asides = 0;
  const auto take = [&](const std::string& path) {
    ++asides;
    move_file(path, cache.path() + "/aside" + std::to_string(asides));
  };
  const std::vector<std::function<void()>> kills{[&] { take(builds.path()); },
                                                 [&] { write_file(record + "/commondir", ""); },
                                                 [&] {
                                                   take(builds.path());
                                                   write_file(record + "/gitdir", "");
                                                 },
                                                 [&] {
                                                   take(builds.path());
                                                   take(record);
                                                 }};
  for (const std::function<void()>& kill : kills) {
    CAPTURE(asides);
    kill();
    write_file(record + "/locked", "initializing");
    moved(made(at, cache, repo.first), repo.second, at);
    CHECK(names_in(builds.path()) == only_second);
    CHECK(names_in(repo.folder.path() + "/.git/worktrees").size() == 1);
    CHECK(said(repo.folder.path(), {"worktree", "list", "--porcelain"}).find("locked") ==
          std::string::npos);
  }
}

TEST_CASE("after a stopped run the folder is made again, without its locks and leftovers") {
  for (const std::string& format : std::vector<std::string>{"files", "reftable"}) {
    CAPTURE(format);
    const Variables refs({{"GIT_DEFAULT_REF_FORMAT", format}});
    const Small repo = small();
    const Folder cache = temp_folder();
    const Repo at = repo_of(repo.folder.path());
    const BuildFolder builds = made(at, cache, repo.first);
    moved(builds, repo.first, at);
    write_file(builds.path() + "/left.txt", "left\n");
    for (const std::string& lock :
         std::vector<std::string>{"index.lock", "HEAD.lock", "reftable/tables.list.lock"}) {
      write_file(record_of(builds, at) + "/" + lock, "");
    }
    CHECK(ran(next_move(builds, repo.second), at.git.folder).status == 128);
    moved(made(at, cache, repo.first, false), repo.second, at);
    CHECK(names_in(builds.path()) == only_second);
    CHECK(file_text(builds.path() + "/a.txt") == "2\n");
  }
}

TEST_CASE("a folder that became another repo, or another repo's worktree, is made again") {
  const Small repo = small();
  const Small other = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  move_file(builds.path(), cache.path() + "/aside1");
  said(cache.path(), {"init", "-q", builds.path()});
  moved(made(at, cache, repo.first), repo.second, at);
  CHECK(names_in(builds.path()) == only_second);
  move_file(builds.path(), cache.path() + "/aside2");
  said(other.folder.path(), {"worktree", "add", "-q", "--detach", builds.path()});
  moved(made(at, cache, repo.first), repo.second, at);
  CHECK(said(builds.path(), {"rev-parse", "HEAD"}) == repo.second);
  CHECK(names_in(other.folder.path() + "/.git/worktrees").size() == 1);
}

TEST_CASE("a folder that cannot be made or removed says why") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  CHECK(usage_error(BuildFolder::open(at, cache.path(), std::string(40, '1'), true))
            .starts_with("git worktree failed: fatal: "));
  if (posix()) {
    const BuildFolder builds = made(at, cache, repo.first);
    const std::string stuck = builds.path() + "/kept";
    write_file(stuck + "/left.o", "left\n");
    set_read_only(stuck, true);
    CHECK(usage_error(BuildFolder::open(at, cache.path() + "/builds", repo.first, false))
              .starts_with("cannot remove " + builds.path() + ": "));
    set_read_only(stuck, false);
  }
}

TEST_CASE("a build folder without an absolute cache path is a bug" * doctest::skip()) {
  const Small repo = small();
  CHECK(!BuildFolder::open(repo_of(repo.folder.path()), "builds", repo.first, true));
}

TEST_CASE("a build folder without an id of its own is a bug" * doctest::skip()) {
  const Small repo = small();
  const Folder cache = temp_folder();
  Repo at = repo_of(repo.folder.path());
  at.git.program = cache.path() + "/git";
  make_script(at.git.program, "#!/bin/sh\ncat > /dev/null\n");
  CHECK(!BuildFolder::open(at, cache.path() + "/builds", repo.first, true));
}
}
