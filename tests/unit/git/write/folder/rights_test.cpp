#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/folder/builds.hpp"
#include "git/write/folder/links/shared.hpp"
#include "git/write/written.hpp"

namespace pickygit {
TEST_CASE("files in folders a build closed are deleted, changed and added as the commit says") {
  const Folder folder = empty_repo();
  for (const std::string& path : std::vector<std::string>{"top.txt", "z/gone", "z/new"}) {
    write_file(folder.path() + "/" + path, "1\n");
  }
  const std::string first = committed(folder.path(), "first");
  remove_file(folder.path() + "/top.txt");
  remove_file(folder.path() + "/z/gone");
  write_file(folder.path() + "/z/new", "2\n");
  write_file(folder.path() + "/z/next", "2\n");
  const std::string second = committed(folder.path(), "second");
  const Folder cache = temp_folder();
  const Repo repo = repo_of(folder.path());
  for (const bool unreadable : std::vector<bool>{false, true}) {
    const BuildFolder builds = made(repo, cache, first);
    moved(builds, first, repo);
    const std::string closed = builds.path() + "/z";
    set_write_only(closed, unreadable);
    set_read_only(closed, true);
    set_read_only(builds.path(), true);
    moved(builds, second, repo);
    CHECK(entries_in(closed) == std::vector<std::string>{"new=2\n", "next=2\n"});
    CHECK(names_in(builds.path()) == std::vector<std::string>{".git", "z"});
  }
}

TEST_CASE("a deleted file that cannot be removed is named, and the commit is not checked out") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.second);
  moved(builds, repo.second, at);
  const std::string place = builds.path() + "/b/c.txt";
  if (posix()) {
    remove_file(place);
    write_file(place + "/in/built.o", "by a build\n");
    set_read_only(place + "/in", true);
  }
  const int held = posix() ? -1 : hold(place);
  CHECK(usage_error(builds.move_to(repo.first)).starts_with("cannot remove " + place + ": "));
  CHECK(said(builds.path(), {"rev-parse", "HEAD"}) == repo.second);
  CHECK((posix() || let_go(held)));
  if (posix()) {
    set_read_only(place + "/in", false);
  }
  moved(builds, repo.first, at);
  CHECK(!path_exists(builds.path() + "/b"));
}

TEST_CASE("a folder behind a link keeps its own rights") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.second);
  for (const std::string& place : std::vector<std::string>{"b/c.txt", "b"}) {
    moved(builds, repo.second, at);
    link_over(shared.path(), builds.path() + "/" + place);
    if (posix()) {
      CHECK(run_program({"chmod", "500", shared.path()}).status == 0);
    }
    moved(builds, repo.second, at);
    if (posix()) {
      CHECK(run_program({"ls", "-ld", shared.path()}).out.starts_with("dr-x------"));
    }
    shared.check_whole();
    set_read_only(shared.path(), false);
  }
}

TEST_CASE("a build folder that a build closed for everyone is an error, never a built commit") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  if (posix()) {
    CHECK(run_program({"chmod", "000", builds.path()}).status == 0);
    CHECK(usage_error(builds.move_to(repo.second)).contains("not a git repository"));
    CHECK(usage_error(BuildFolder::open(at, cache.path() + "/builds", repo.first, true))
              .starts_with("cannot remove " + builds.path() + ": "));
    CHECK(run_program({"chmod", "700", builds.path()}).status == 0);
  }
  moved(made(at, cache, repo.first), repo.second, at);
  CHECK(file_text(builds.path() + "/a.txt") == "2\n");
}
}
