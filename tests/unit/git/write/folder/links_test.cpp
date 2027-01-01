#include <doctest/doctest.h>

#include <cstddef>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/folder/builds.hpp"
#include "git/write/folder/links/shared.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
struct Vendor {
  Folder folder;
  std::string without{};
  std::string with{};
  std::string as_file{};
};

Vendor vendor() {
  Folder folder = empty_repo();
  const std::string path = folder.path() + "/vendor";
  write_file(folder.path() + "/a.txt", "1\n");
  std::string without = committed(folder.path(), "no vendor folder");
  write_file(path + "/x.h", "vendored\n");
  write_file(path + "/deep/z.h", "vendored\n");
  write_file(path + "/empty/.gitkeep", "");
  std::string with = committed(folder.path(), "a vendor folder");
  said(folder.path(), {"rm", "-r", "-q", "vendor"});
  write_file(path, "a file now\n");
  std::string as_file = committed(folder.path(), "a vendor file");
  return {.folder = std::move(folder),
          .without = std::move(without),
          .with = std::move(with),
          .as_file = std::move(as_file)};
}

bool link_left(const Vendor& repo, const std::string& from, const std::string& link,
               const std::string& to, const std::string& behind = "") {
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, from);
  moved(builds, from, at);
  const std::string place = builds.path() + "/" + link;
  link_over(shared.path() + behind, place);
  const GitCommand command = next_move(builds, to);
  const bool left = path_exists(place);
  CHECK(ran(command, at.git.folder) == Ran{0, "", ""});
  shared.check_whole();
  CHECK(said(builds.path(), {"rev-parse", "HEAD"}) == to);
  CHECK(said(builds.path(), {"status", "--porcelain"}).empty());
  return left;
}
}

TEST_CASE("a move that adds files where a build left a link keeps the files behind it") {
  const Vendor repo = vendor();
  CHECK(!link_left(repo, repo.without, "vendor", repo.with));
  CHECK(!link_left(repo, repo.without, "vendor", repo.as_file));
}

TEST_CASE("a move that deletes files of a folder a build turned into a link keeps those behind") {
  const Vendor repo = vendor();
  CHECK(!link_left(repo, repo.with, "vendor", repo.without));
  CHECK(!link_left(repo, repo.with, "vendor", repo.as_file));
  CHECK(!link_left(repo, repo.with, "vendor/deep", repo.without, "/deep"));
}

TEST_CASE("a move to the same commit restores a folder a build turned into a link") {
  const Vendor repo = vendor();
  CHECK(!link_left(repo, repo.with, "vendor", repo.with));
  CHECK(!link_left(repo, repo.with, "vendor/deep", repo.with, "/deep"));
}

TEST_CASE("a folder that becomes a file keeps the files behind every link inside it") {
  const Vendor repo = vendor();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.with);
  moved(builds, repo.with, at);
  const std::string inside = builds.path() + "/vendor";
  write_file(inside + "/next/built.o", "by a build\n");
  for (const std::string& link :
       std::vector<std::string>{"link1", "link2", "link3", "next/link4"}) {
    link_folder(shared.path(), inside + "/" + link);
  }
  const GitCommand command = next_move(builds, repo.as_file);
  CHECK(!path_exists(inside));
  CHECK(ran(command, at.git.folder) == Ran{0, "", ""});
  CHECK(file_text(inside) == "a file now\n");
  shared.check_whole();
}

TEST_CASE("a folder in the place of a file goes without the files behind the links in it") {
  const Vendor repo = vendor();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  for (const std::string& to : std::vector{repo.with, repo.without}) {
    const BuildFolder builds = made(at, cache, repo.with);
    moved(builds, repo.with, at);
    const std::string place = builds.path() + "/vendor/x.h";
    remove_file(place);
    write_file(place + "/next/built.o", "by a build\n");
    link_folder(shared.path(), place + "/junction");
    symlink_folder(shared.path(), place + "/next/symlink");
    const GitCommand command = next_move(builds, to);
    CHECK(!path_exists(place));
    shared.check_whole();
    CHECK(ran(command, at.git.folder) == Ran{0, "", ""});
    CHECK(file_text(place) == (to == repo.with ? "vendored\n" : ""));
  }
}

TEST_CASE("links whose files a build told git to take as unchanged are found too") {
  const Vendor repo = vendor();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  for (const std::string& to : std::vector{repo.with, repo.without, repo.as_file}) {
    const BuildFolder builds = made(at, cache, repo.with);
    moved(builds, repo.with, at);
    said(builds.path(), {"update-index", "--assume-unchanged", "vendor/x.h", "vendor/deep/z.h"});
    link_over(shared.path(), builds.path() + "/vendor");
    moved(builds, to, at);
    CHECK(said(builds.path(), {"status", "--porcelain"}).empty());
    shared.check_whole();
  }
}

TEST_CASE("a link in the place of git's record goes without the files behind it") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  for (const bool reuse : {true, false}) {
    CAPTURE(reuse);
    const std::string record = record_of(made(at, cache, repo.first), at);
    link_over(shared.path(), record);
    const BuildFolder again = made(at, cache, repo.first, reuse);
    shared.check_whole();
    CHECK(path_exists(record + "/gitdir"));
    moved(again, repo.second, at);
    CHECK(said(again.path(), {"rev-parse", "HEAD"}) == repo.second);
    CHECK(names_in(repo.folder.path() + "/.git/worktrees").size() == 1);
    shared.check_whole();
  }
}

TEST_CASE("a submodule's folder keeps a link in it, a link in its place goes") {
  const Small repo = small();
  const std::string& path = repo.folder.path();
  said(path, {"update-index", "--add", "--cacheinfo", "160000," + repo.first + ",sub"});
  said(path, {"commit", "-q", "-m", "with a submodule"});
  const std::string commit = said(path, {"rev-parse", "HEAD"});
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(path);
  const BuildFolder builds = made(at, cache, commit);
  moved(builds, commit, at);
  const std::string sub = builds.path() + "/sub";
  link_folder(shared.path(), sub + "/lib");
  moved(builds, commit, at);
  CHECK(names_in(sub) == std::vector<std::string>{"lib"});
  moved(builds, repo.second, at);
  CHECK(!path_exists(sub));
  link_folder(shared.path(), sub);
  moved(builds, commit, at);
  CHECK(names_in(sub).empty());
  shared.check_whole();
}

TEST_CASE("a plain file in the way of a folder is replaced") {
  const Vendor repo = vendor();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.without);
  moved(builds, repo.without, at);
  write_file(builds.path() + "/vendor", "by a build\n");
  moved(builds, repo.with, at);
  CHECK(file_text(builds.path() + "/vendor/x.h") == "vendored\n");
}

TEST_CASE("making the folder anew keeps the files behind every link in it") {
  const Vendor repo = vendor();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.with);
  moved(builds, repo.with, at);
  link_folder(shared.path(), builds.path() + "/untracked");
  write_file(builds.path() + "/out/built.o", "by a build\n");
  link_folder(shared.path(), builds.path() + "/out/lib");
  move_file(builds.path() + "/vendor", cache.path() + "/aside");
  link_folder(shared.path(), builds.path() + "/vendor");
  made(at, cache, repo.with, false);
  CHECK(names_in(builds.path()) == std::vector<std::string>{".git"});
  shared.check_whole();
  move_file(builds.path(), cache.path() + "/aside2");
  link_folder(shared.path(), builds.path());
  made(at, cache, repo.with);
  CHECK(names_in(builds.path()) == std::vector<std::string>{".git"});
  shared.check_whole();
}

TEST_CASE("git refuses a commit whose path leads out of the folder, and a link there stays") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  const std::string beside = cache.path() + "/builds/beside";
  link_folder(shared.path(), beside);
  const std::string after = builds.path() + "/z";
  const std::string blob =
      "100644 blob " + said(at.git.folder, {"hash-object", "-w", "--stdin"}, "x") + "\t";
  const std::vector<std::vector<std::string>> paths{{"..", "beside"}, {"b", "..", "..", "beside"},
                                                    {".."},           {"b", ".."},
                                                    {"..\\beside"},   {"C:beside"},
                                                    {"\\beside"}};
  for (const std::vector<std::string>& steps : paths) {
    std::string path = steps.back();
    std::string entry = blob + path;
    for (const std::string& step : steps | std::views::reverse | std::views::drop(1)) {
      entry = "040000 tree " + said(at.git.folder, {"mktree"}, entry + "\n") + "\t" + step;
      path = step + "/" + path;
    }
    CAPTURE(path);
    const std::string tree = said(at.git.folder, {"mktree"}, entry + "\n" + blob + "z\n");
    const std::string commit = said(at.git.folder, {"commit-tree", "-m", "crafted", tree});
    link_over(shared.path(), after);
    const GitCommand command = next_move(builds, commit);
    CHECK(!path_exists(after));
    const Ran move = ran(command, at.git.folder);
    const bool leads_out = !posix() || steps.size() > 1 || path == "..";
    CHECK(move.status == (leads_out ? 128 : 0));
    CHECK(move.err.starts_with("error: invalid path '" + path + "'") == leads_out);
    CHECK(path_exists(beside));
    shared.check_whole();
  }
}

TEST_CASE("a folder whose name begins or ends with two dots comes and goes with its commit") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  const std::vector<std::string> before = names_in(builds.path());
  for (const std::string& name : std::vector<std::string>{"..b", posix() ? "a.." : "..c"}) {
    CAPTURE(name);
    write_file(repo.folder.path() + "/" + name + "/x", "x\n");
    const std::string place = builds.path() + "/" + name + "/x";
    moved(builds, committed(repo.folder.path(), "two dots"), at);
    CHECK(file_text(place) == "x\n");
    remove_file(place);
    write_file(place + "/built.o", "by a build\n");
    moved(builds, repo.first, at);
    CHECK(names_in(builds.path()) == before);
  }
}

TEST_CASE("a link at a full path in a commit stays, and a link at its next path still goes") {
  const Small repo = small();
  const Folder cache = temp_folder();
  const Shared shared{};
  const Repo at = repo_of(repo.folder.path());
  const BuildFolder builds = made(at, cache, repo.first);
  moved(builds, repo.first, at);
  const std::string beside = cache.path() + "/beside";
  link_folder(shared.path(), beside);
  link_folder(shared.path(), builds.path() + "/z");
  const std::string blob = said(at.git.folder, {"hash-object", "-w", "--stdin"}, "x");
  std::string id{};
  for (std::size_t digit = 0; digit < blob.size(); digit += 2) {
    id += static_cast<char>(std::stoi(blob.substr(digit, 2), nullptr, 16));
  }
  const std::string tree =
      said(at.git.folder, {"hash-object", "-w", "-t", "tree", "--literally", "--stdin"},
           "100644 " + beside + '\0' + id + "100644 z" + '\0' + id);
  const std::string commit = said(at.git.folder, {"commit-tree", "-m", "crafted", tree});
  const Ran move = ran(next_move(builds, commit), at.git.folder);
  CHECK(move.status == 128);
  CHECK(move.err.starts_with("error: invalid path '" + beside + "'"));
  CHECK(path_exists(beside));
  CHECK(!path_exists(builds.path() + "/z"));
  shared.check_whole();
}
}
