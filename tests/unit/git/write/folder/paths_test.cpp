#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/plan/trees.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/folder/builds.hpp"
#include "git/write/folder/links/shared.hpp"
#include "git/write/trees.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
std::string commit_of(const Repo& repo, const std::string& path) {
  const std::vector<TreeStep> steps{
      {.removed = {},
       .entries = {{.path = path, .mode = "100644", .id = {}, .text = "tracked\n"}}}};
  const Result<std::vector<Draft>> drafts = write_trees(repo, std::nullopt, steps);
  REQUIRE(drafts);
  return drafts->front().commit;
}
}

TEST_CASE("a file whose name is not UTF-8 is written, or the error names it") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const std::string name = std::string("caf") + '\xFF' + "e";
  const std::string commit = commit_of(at, name);
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  const Result<GitCommand> command = builds.move_to(commit);
  const bool written = command && ran(*command, at.git.folder).status == 0;
  CHECK(written == holds_non_utf8_names());
  CHECK((!written || file_text(builds.path() + "/" + name) == "tracked\n"));
  CHECK((posix() || usage_error(command) == "path is not UTF-8: " + builds.path() + "/caf\\xFFe"));
  moved(builds, repo.second, at);
}

TEST_CASE("links deeper than Windows paths may go are found, and so deep a folder is deleted") {
  const Folder folder = empty_repo();
  said(folder.path(), {"config", "core.longpaths", "true"});
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo repo = repo_of(folder.path());
  const std::string top(80, 'a');
  const std::string below = std::string(80, 'b') + "/" + std::string(80, 'c');
  const std::string commit = commit_of(repo, top + "/" + below + "/x.h");
  const BuildFolder builds = made(repo, cache, commit);
  moved(builds, commit, repo);
  move_file(builds.path() + "/" + top, cache.path() + "/old");
  CHECK(file_text(cache.path() + "/old/" + below + "/x.h") == "tracked\n");
  write_file(cache.path() + "/new/" + std::string(80, 'b') + "/built.o", "by a build\n");
  link_folder(shared.path(), cache.path() + "/new/" + below);
  move_file(cache.path() + "/new", builds.path() + "/" + top);
  moved(builds, commit, repo);
  shared.check_whole();
  CHECK(said(builds.path(), {"ls-files", "--deleted", "--modified"}).empty());
  made(repo, cache, commit, false);
  CHECK(names_in(builds.path()) == std::vector<std::string>{".git"});
}

TEST_CASE("a build folder on a network share loses its links and its leftovers too") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  const std::string share =
      "//localhost/" + cache.path().substr(0, 1) + "$" + cache.path().substr(2);
  const std::string place = (!posix() && path_exists(share) ? share : cache.path()) + "/builds";
  const Result<BuildFolder> builds = BuildFolder::open(at, place, repo.second, true);
  CHECK_MESSAGE(builds, usage_error(builds));
  REQUIRE(builds);
  CHECK(builds->path().starts_with(utf8_text(native(place)) + "/"));
  moved(*builds, repo.second, at);
  const std::string here = cache.path() + builds->path().substr(place.size() - 7);
  link_over(shared.path(), here + "/b");
  moved(*builds, repo.second, at);
  CHECK(file_text(here + "/b/c.txt") == "new\n");
  write_file(here + "/out/built.o", "by a build\n");
  CHECK(BuildFolder::open(at, place, repo.first, false).has_value());
  CHECK(names_in(here) == std::vector<std::string>{".git"});
  shared.check_whole();
}
}
