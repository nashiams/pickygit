#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
std::string line_of(char letter, std::size_t size) { return std::string(size - 1, letter) + "\n"; }

std::string id_of(const std::string& folder, const std::string& name) {
  return run_git(folder, {"rev-parse", name}).out;
}
}

TEST_CASE("a blob longer than a pipe holds arrives whole between short ones asked with it") {
  const Folder repo = real_change("cobra", 3);
  const Git git = git_in(repo.path());
  const std::string text = line_of('x', 300000);
  const std::string id = git.run({"hash-object", "-w", "--stdin"}, text).value_or("");
  const std::string small =
      "6159c1cc19d453a33a229cf81abac093c4f36796 blob 68\n"
      "// +build !windows\n\npackage cobra\n\nvar preExecHookFn func(*Command)\n\n";
  CHECK(git.exchange({"cat-file", "--batch"},
                     {"HEAD:command_notwin.go\n", id, "HEAD:nope\n", "HEAD:command_notwin.go\n"},
                     Answer::object) ==
        std::vector<std::string>{small,
                                 id.substr(0, id.size() - 1) + " blob 300000\n" + text + "\n",
                                 "HEAD:nope missing\n", small});
}

TEST_CASE("a path longer than a group gets its answer between short paths") {
  const Folder repo = real_change("cobra", 3);
  write_file(repo.path() + "/.git/info/attributes", "a filter=\nb filter=lfs\n");
  const std::string path(5000, 'p');
  const std::string nul(1, '\0');
  const std::string filter = nul + "filter" + nul;
  CHECK(git_in(repo.path())
            .exchange({"check-attr", "-z", "--stdin", "filter"},
                      {"a" + nul, "b" + nul, path + nul, "b" + nul, "a" + nul},
                      Answer::attribute) ==
        std::vector<std::string>{"a" + filter + nul, "b" + filter + "lfs" + nul,
                                 path + filter + "unspecified" + nul, "b" + filter + "lfs" + nul,
                                 "a" + filter + nul});
}

TEST_CASE("git gets at most 4096 bytes of requests before its answers are read" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const std::vector<std::string> sizes{
      "-c",
      "alias.x=!while dd bs=65536 count=1 2>/dev/null >c && [ -s c ]; do "
      "n=$(($(wc -c <c))); sed \"s/.*/$n missing/\" c; done",
      "x"};
  const Git git = git_in(folder.path());
  CHECK(git.exchange(sizes, {line_of('a', 4000), line_of('b', 96), line_of('c', 4000)},
                     Answer::object) ==
        std::vector<std::string>{"4096 missing\n", "4096 missing\n", "4000 missing\n"});
  CHECK(git.exchange(sizes, {line_of('a', 4000), line_of('b', 97)}, Answer::object) ==
        std::vector<std::string>{"4000 missing\n", "97 missing\n"});
}

TEST_CASE("a git that stops partway through its requests fails the exchange" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Git git = git_in(folder.path());
  const std::string stops = "alias.x=!read r; echo a missing; echo fatal: stopped >&2; exit 1";
  CHECK(usage_error(git.exchange({"-c", stops, "x"}, {"a\n", "b\n", "c\n"}, Answer::object)) ==
        "git x failed: fatal: stopped");
  const std::string unread = "alias.x=!echo a missing; echo b missing";
  CHECK(usage_error(git.exchange({"-c", unread, "x"}, {line_of('a', 100000), "b\n"},
                                 Answer::object)) == "git x failed: Broken pipe");
}

TEST_CASE("git is asked only for the sides that exist, and for a binary only its new one" *
          doctest::skip(!posix())) {
  const Folder folder = real_change("cobra", 3);
  const Folder fake = temp_folder();
  write_file(folder.path() + "/data.bin", std::string("\0old", 4));
  CHECK(run_git(folder.path(), {"add", "-A"}).status == 0);
  CHECK(run_git(folder.path(), {"commit", "-q", "-m", "all"}).status == 0);
  const std::string commit = id_of(folder.path(), "HEAD").substr(0, 40);
  CHECK(
      run_git(folder.path(), {"update-index", "--add", "--cacheinfo", "160000," + commit + ",0sub"})
          .status == 0);
  write_file(folder.path() + "/0sub/keep", "");
  remove_file(folder.path() + "/0sub/keep");
  const std::string old = run_git(folder.path(), {"show", "HEAD:command_win.go"}).out;
  write_file(folder.path() + "/command_win.go", "edited\n");
  write_file(folder.path() + "/added.txt", "added\n");
  write_file(folder.path() + "/data.bin", std::string("\0new!", 5));
  remove_file(folder.path() + "/command_notwin.go");
  const std::string program = git_in(folder.path()).program;
  const std::string asked = fake.path() + "/asked";
  write_file(fake_git(fake.path(), "cat-file"),
             "#!/bin/sh\ncase \" $* \" in *\" cat-file \"*)\n  tee '" + asked + "' | '" + program +
                 "' \"$@\"\n  exit ;;\nesac\nexec '" + program + "' \"$@\"\n");
  const PathVariable path(
      {fake.path(), program.substr(0, program.find_last_of('/')), "/usr/bin", "/bin"});
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change = read_change(repo).value_or(Uncommitted{});
  const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
  std::vector<std::string> rows{};
  for (const FileText& text : read_files(repo, change, files).value_or(std::vector<FileText>{})) {
    rows.push_back(text.old_text + "|" + text.new_text + "|" + std::to_string(text.new_bytes));
  }
  CHECK(rows == std::vector<std::string>{"||0", "|added\n|6",
                                         "// +build !windows\n\npackage cobra\n\n"
                                         "var preExecHookFn func(*Command)\n||0",
                                         old + "|edited\n|7", "||5"});
  CHECK(run_git(folder.path(), {"-c", "alias.x=!cat '" + asked + "'", "x"}).out ==
        id_of(folder.path(), change.tree + ":added.txt") +
            id_of(folder.path(), "HEAD:command_notwin.go") +
            id_of(folder.path(), change.tree + ":command_win.go") +
            id_of(folder.path(), "HEAD:command_win.go") +
            id_of(folder.path(), change.tree + ":data.bin"));
}
}
