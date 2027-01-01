#pragma once
#include <doctest/doctest.h>

#include <string>
#include <utility>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/written.hpp"

namespace pickygit {
struct Small {
  Folder folder;
  std::string first{};
  std::string second{};
};

inline Small small() {
  Folder folder = empty_repo();
  write_file(folder.path() + "/.gitignore", "*.o\n");
  write_file(folder.path() + "/a.txt", "1\n");
  std::string first = committed(folder.path(), "first");
  write_file(folder.path() + "/a.txt", "2\n");
  write_file(folder.path() + "/b/c.txt", "new\n");
  std::string second = committed(folder.path(), "second");
  return {.folder = std::move(folder), .first = std::move(first), .second = std::move(second)};
}

inline BuildFolder made(const Repo& repo, const Folder& cache, const std::string& commit,
                        bool reuse = true) {
  const Result<BuildFolder> folder =
      BuildFolder::open(repo, cache.path() + "/builds", commit, reuse);
  CHECK_MESSAGE(folder, usage_error(folder));
  REQUIRE(folder);
  return *folder;
}

inline GitCommand next_move(const BuildFolder& builds, const std::string& commit) {
  const Result<GitCommand> command = builds.move_to(commit);
  CHECK_MESSAGE(command, usage_error(command));
  REQUIRE(command);
  return *command;
}

inline void moved(const BuildFolder& builds, const std::string& commit, const Repo& repo) {
  CHECK(ran(next_move(builds, commit), repo.git.folder) == Ran{0, "", ""});
}

inline std::string record_of(const BuildFolder& builds, const Repo& repo) {
  return repo.git.folder + "/.git/worktrees/" +
         builds.path().substr(builds.path().find_last_of('/') + 1);
}
}
