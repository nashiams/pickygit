#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"
#include "git/write/move.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
const std::vector<std::string> backups{"for-each-ref", "--format=%(refname) %(objectname)",
                                       "refs/pickygit/"};

struct Side {
  std::string branch{};
  Repo repo{};
  std::vector<Result<std::string>> moved{};
};

std::string child_of(const std::string& folder, const std::string& parent) {
  return said(folder, {"commit-tree", "-p", parent, "-m", "next", parent + "^{tree}"});
}

std::string repo_changed(const Result<std::string>& moved) {
  REQUIRE(!moved);
  CHECK(moved.error().exit == Exit::repo_changed);
  return moved.error().message;
}

std::string busy_git(const std::string& folder, const std::string& program, int others) {
  make_script(folder + "/git",
              "#!/bin/sh\ncase \" $* \" in *\" update-ref \"*)\n"
              "  n=$('" +
                  program +
                  "' for-each-ref refs/pickygit | wc -l)\n"
                  "  [ $n -ge " +
                  std::to_string(others) + " ] || '" + program +
                  "' update-ref refs/pickygit/backup/$((n + 1)) HEAD ;;\nesac\nexec '" + program +
                  "' \"$@\"\n");
  return folder + "/git";
}
}

TEST_CASE("a branch moves, its old tip is kept, and the synced index matches the files") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = repo_of(folder.path());
  said(folder.path(), {"checkout", "-q", "-B", "topic"});
  const std::string from = said(folder.path(), {"rev-parse", "HEAD"});
  const std::string to = "c8289c1030";
  const std::string tip = said(folder.path(), {"rev-parse", to});
  const std::string staged = said(folder.path(), {"write-tree"});
  const std::string log = folder.path() + "/.git/pickygit/git.log";
  write_file(log, "an old error\n");
  CHECK(move_branch(repo, {.branch = "topic", .from = from, .to = tip}) ==
        "refs/pickygit/backup/1");
  CHECK(file_text(log).empty());
  CHECK(said(folder.path(), {"symbolic-ref", "HEAD"}) == "refs/heads/topic");
  CHECK(said(folder.path(), {"rev-parse", "HEAD"}) == tip);
  CHECK(said(folder.path(), backups) == "refs/pickygit/backup/1 " + from);
  CHECK(said(folder.path(), {"log", "-g", "-1", "--format=%gs", "HEAD"}) == "pickygit apply");
  CHECK(names_in(folder.path() + "/.git/pickygit") == std::vector<std::string>{"git.log"});
  CHECK(index_tree(repo) == staged);
  CHECK(sync_index(repo, from, tip));
  CHECK(said(folder.path(), {"status", "--porcelain"}).empty());
  CHECK(index_tree(repo) == said(folder.path(), {"rev-parse", "HEAD^{tree}"}));
}

TEST_CASE("a detached head moves alone, and the backup takes the number after the highest") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string from = said(folder.path(), {"rev-parse", "HEAD"});
  said(folder.path(), {"branch", "other"});
  for (const std::string& name : std::vector<std::string>{"1", "2", "12", "old"}) {
    said(folder.path(), {"update-ref", "refs/pickygit/backup/" + name, from});
  }
  const std::string to = child_of(folder.path(), from);
  CHECK(move_branch(repo_of(folder.path()), {.branch = {}, .from = from, .to = to}));
  CHECK(said(folder.path(), {"rev-parse", "HEAD"}) == to);
  CHECK(run_git(folder.path(), {"symbolic-ref", "-q", "HEAD"}).status == 1);
  CHECK(said(folder.path(), {"rev-parse", "other", "refs/pickygit/backup/13"}) ==
        from + "\n" + from);
}

TEST_CASE("the first commits of a branch leave no backup") {
  const Folder folder = empty_repo();
  write_file(folder.path() + "/a", "x\n");
  const std::string tree = said(folder.path(), {"hash-object", "-t", "tree", "-w", "--stdin"});
  const std::string to = said(folder.path(), {"commit-tree", "-m", "first", tree});
  const Repo repo = repo_of(folder.path());
  CHECK(move_branch(repo, {.branch = "main", .from = {}, .to = to}) == "");
  CHECK(sync_index(repo, tree, to));
  CHECK(said(folder.path(), {"for-each-ref", "--format=%(refname) %(objectname)"}) ==
        "refs/heads/main " + to);
  CHECK(said(folder.path(), {"status", "--porcelain"}) == "?? a");
}

TEST_CASE("a branch or head that moved, went or came meanwhile is a changed repo") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = repo_of(folder.path());
  const std::string from = said(folder.path(), {"rev-parse", "HEAD"});
  const std::string to = child_of(folder.path(), from);
  const std::string changed = "the repo changed since the plan; run pickygit again";
  said(folder.path(), {"checkout", "-q", "--detach", "HEAD~1"});
  CHECK(repo_changed(move_branch(repo, {.branch = {}, .from = from, .to = to})) == changed);
  said(folder.path(), {"checkout", "-q", "-b", "moved"});
  CHECK(repo_changed(move_branch(repo, {.branch = "moved", .from = from, .to = to})) == changed);
  CHECK(repo_changed(move_branch(repo, {.branch = "moved", .from = {}, .to = to})) == changed);
  said(folder.path(), {"symbolic-ref", "HEAD", "refs/heads/gone"});
  CHECK(repo_changed(move_branch(repo, {.branch = "gone", .from = from, .to = to})) == changed);
  said(folder.path(), {"symbolic-ref", "HEAD", "refs/heads/moved"});
  CHECK(said(folder.path(), backups).empty());
  CHECK(said(folder.path(), {"rev-parse", "HEAD", "moved"}) ==
        said(folder.path(), {"rev-parse", from + "~1", from + "~1"}));
}

TEST_CASE("a head that is on another branch than the plan's is a changed repo") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = repo_of(folder.path());
  const std::string from = said(folder.path(), {"rev-parse", "HEAD"});
  const std::string to = child_of(folder.path(), from);
  const std::string changed = "the repo changed since the plan; run pickygit again";
  said(folder.path(), {"branch", "planned"});
  CHECK(repo_changed(move_branch(repo, {.branch = "planned", .from = from, .to = to})) == changed);
  said(folder.path(), {"checkout", "-q", "-b", "fix"});
  CHECK(repo_changed(move_branch(repo, {.branch = {}, .from = from, .to = to})) == changed);
  CHECK(repo_changed(move_branch(repo, {.branch = "planned", .from = from, .to = to})) == changed);
  CHECK(said(folder.path(), {"symbolic-ref", "HEAD"}) == "refs/heads/fix");
  CHECK(said(folder.path(), {"rev-parse", "fix", "planned"}) == from + "\n" + from);
  CHECK(said(folder.path(), backups).empty());
}

TEST_CASE("a lock that a killed move left at a backup number is passed over") {
  const Folder folder = empty_repo();
  write_file(folder.path() + "/a", "x\n");
  const std::string from = committed(folder.path(), "base");
  write_file(folder.path() + "/.git/refs/pickygit/backup/1.lock", "");
  CHECK(move_branch(repo_of(folder.path()),
                    {.branch = "main", .from = from, .to = child_of(folder.path(), from)}));
  CHECK(said(folder.path(), backups) == "refs/pickygit/backup/2 " + from);
}

TEST_CASE("a branch that cannot be written is tried once" * doctest::skip(!posix())) {
  const Folder folder = empty_repo();
  write_file(folder.path() + "/a", "x\n");
  const std::string from = committed(folder.path(), "base");
  const std::string to = child_of(folder.path(), from);
  const std::string log = folder.path() + "/.git/logs/refs/heads/main";
  set_read_only(log, true);
  CHECK(usage_error(move_branch(repo_of(folder.path()), {.branch = "main", .from = from, .to = to}))
            .starts_with("git update-ref failed: fatal: "));
  CHECK(said(folder.path(), {"rev-parse", "main"}) == from);
  CHECK(said(folder.path(), backups) == "refs/pickygit/backup/1 " + from);
  set_read_only(log, false);
}

TEST_CASE("a hook that refuses the move changes nothing and leaves no lock") {
  const Folder folder = empty_repo();
  write_file(folder.path() + "/a", "x\n");
  const std::string from = committed(folder.path(), "base");
  const std::string to = child_of(folder.path(), from);
  const Repo repo = repo_of(folder.path());
  const std::string hook = folder.path() + "/.git/hooks/reference-transaction";
  const std::string refuse = "#!/bin/sh\nexit 1\n";
  make_script(hook, refuse);
  const std::string err = run_git(folder.path(), {"update-ref", "refs/heads/main", to, from}).err;
  const std::string why = "git update-ref failed: " + err.substr(0, err.find('\n'));
  CHECK(usage_error(move_branch(repo, {.branch = "main", .from = from, .to = to})) == why);
  remove_file(hook);
  said(folder.path(), {"symbolic-ref", "HEAD", "refs/heads/new"});
  make_script(hook, refuse);
  CHECK(usage_error(move_branch(repo, {.branch = "new", .from = {}, .to = to})) == why);
  remove_file(hook);
  said(folder.path(), {"symbolic-ref", "HEAD", "refs/heads/main"});
  CHECK(said(folder.path(), {"for-each-ref", "--format=%(refname) %(objectname)"}) ==
        "refs/heads/main " + from);
  CHECK(move_branch(repo, {.branch = "main", .from = from, .to = to}));
  CHECK(said(folder.path(), backups) == "refs/pickygit/backup/1 " + from);
}

TEST_CASE("a move that another commit follows at once is still a move") {
  const Folder folder = empty_repo();
  write_file(folder.path() + "/a", "x\n");
  const std::string from = committed(folder.path(), "base");
  const std::string to = child_of(folder.path(), from);
  const std::string later = child_of(folder.path(), to);
  make_script(folder.path() + "/.git/hooks/reference-transaction",
              "#!/bin/sh\n[ \"$1\" = committed ] && [ ! -f .git/followed ] || exit 0\n"
              "echo x > .git/followed\ngit update-ref HEAD " +
                  later + "\n");
  CHECK(move_branch(repo_of(folder.path()), {.branch = "main", .from = from, .to = to}) ==
        "refs/pickygit/backup/1");
  CHECK(said(folder.path(), {"rev-parse", "main"}) == later);
}

TEST_CASE("two worktrees that move at the same time each keep a backup of every move") {
  constexpr int moves = 4;
  const Folder folder = empty_repo();
  write_file(folder.path() + "/a", "x\n");
  const std::string first = committed(folder.path(), "base");
  const std::string second = child_of(folder.path(), first);
  const Folder linked = temp_folder();
  said(folder.path(), {"worktree", "add", "-q", "-b", "other", linked.path()});
  std::array<Side, 2> sides{{{.branch = "main", .repo = repo_of(folder.path()), .moved = {}},
                             {.branch = "other", .repo = repo_of(linked.path()), .moved = {}}}};
  std::vector<std::thread> started{};
  started.reserve(sides.size());
  for (Side& side : sides) {
    started.emplace_back([&side, &first, &second] {
      for (int turn = 0; turn < moves; ++turn) {
        const bool back = turn % 2 == 1;
        side.moved.push_back(move_branch(
            side.repo,
            {.branch = side.branch, .from = back ? second : first, .to = back ? first : second}));
      }
    });
  }
  for (std::thread& thread : started) {
    thread.join();
  }
  std::string kept{};
  for (int number = 1; number <= 2 * moves; ++number) {
    kept += "refs/pickygit/backup/" + std::to_string(number) + "\n";
  }
  for (const Side& side : sides) {
    for (const Result<std::string>& one : side.moved) {
      CHECK(one);
    }
  }
  CHECK(run_git(folder.path(),
                {"for-each-ref", "--format=%(refname)", "--sort=version:refname", "refs/pickygit/"})
            .out == kept);
  CHECK(said(folder.path(), {"rev-parse", "main", "other"}) == first + "\n" + first);
}

TEST_CASE("a backup number taken meanwhile is passed over, ten times at most" *
          doctest::skip(!posix())) {
  const std::vector<std::pair<int, std::size_t>> rows{{1, 2}, {9, 10}, {10, 10}};
  for (const auto& [others, kept] : rows) {
    CAPTURE(others);
    const Folder folder = empty_repo();
    write_file(folder.path() + "/a", "x\n");
    const std::string from = committed(folder.path(), "base");
    const std::string to = child_of(folder.path(), from);
    Repo repo = repo_of(folder.path());
    const Folder fake = temp_folder();
    repo.git.program = busy_git(fake.path(), repo.git.program, others);
    const Result<std::string> moved = move_branch(repo, {.branch = "main", .from = from, .to = to});
    CHECK(moved.has_value() == (others < 10));
    CHECK(said(folder.path(), {"rev-parse", "main"}) == (others < 10 ? to : from));
    CHECK(names_in(folder.path() + "/.git/refs/pickygit/backup").size() == kept);
  }
}

TEST_CASE("a move in a repo git cannot read fails with git's line" * doctest::skip(!posix())) {
  const Folder folder = empty_repo();
  const Repo repo{
      .git = {.program = fake_git(folder.path(), "for-each-ref"), .folder = folder.path()},
      .git_dir = ".git"};
  CHECK(usage_error(move_branch(repo, {.branch = "main", .from = {}, .to = "x"})) ==
        "git for-each-ref failed: fatal: the test stops for-each-ref");
}
}
