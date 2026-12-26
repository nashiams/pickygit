#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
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
  const Folder repo = fixture("states/basic");
  const Git git = git_in(repo.path());
  const std::string text = line_of('x', 300000);
  const std::string id = git.run({"hash-object", "-w", "--stdin"}, text).value_or("");
  const std::string small = "61780798228d17af2d34fce4cfbdf35556832472 blob 2\nb\n\n";
  CHECK(git.exchange({"cat-file", "--batch"},
                     {"HEAD:sub/b.txt\n", id, "HEAD:nope\n", "HEAD:sub/b.txt\n"}, Answer::object) ==
        std::vector<std::string>{small,
                                 id.substr(0, id.size() - 1) + " blob 300000\n" + text + "\n",
                                 "HEAD:nope missing\n", small});
}

TEST_CASE("a line answer is one line, whatever size the object it names") {
  const Folder repo = fixture("states/basic");
  const Git git = git_in(repo.path());
  const std::string id =
      git.run({"hash-object", "-w", "--stdin"}, line_of('x', 300000)).value_or("");
  const std::string small = "61780798228d17af2d34fce4cfbdf35556832472 blob 2\n";
  CHECK(git.exchange({"cat-file", "--batch-check"},
                     {"HEAD:sub/b.txt\n", id, "HEAD:nope\n", "HEAD:sub/b.txt\n"}, Answer::line) ==
        std::vector<std::string>{small, id.substr(0, id.size() - 1) + " blob 300000\n",
                                 "HEAD:nope missing\n", small});
}

TEST_CASE("a path longer than a group gets its answer between short paths") {
  const Folder repo = fixture("states/basic");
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

TEST_CASE("git gets at most 4096 bytes of requests before its answers are read") {
  const Folder folder = temp_folder();
  if (posix()) {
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
}

TEST_CASE("a git that stops partway through its requests fails the exchange") {
  const Folder folder = temp_folder();
  if (posix()) {
    const Git git = git_in(folder.path());
    const std::string stops = "alias.x=!read r; echo a missing; echo fatal: stopped >&2; exit 1";
    CHECK(usage_error(git.exchange({"-c", stops, "x"}, {"a\n", "b\n", "c\n"}, Answer::object)) ==
          "git x failed: fatal: stopped");
    const std::string unread = "alias.x=!echo a missing; echo b missing";
    CHECK(usage_error(git.exchange({"-c", unread, "x"}, {line_of('a', 100000), "b\n"},
                                   Answer::object)) == "git x failed: Broken pipe");
  }
}

TEST_CASE("git is asked for each stored side's text unless binary, and each new side's size") {
  const Folder folder = fixture("states/basic");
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
  const std::string old = run_git(folder.path(), {"show", "HEAD:a.txt"}).out;
  write_file(folder.path() + "/a.txt", "edited\n");
  write_file(folder.path() + "/added.txt", "added\n");
  write_file(folder.path() + "/data.bin", std::string("\0new!", 5));
  remove_file(folder.path() + "/sub/b.txt");
  const std::string program = git_in(folder.path()).program;
  if (posix()) {
    const std::string texts = fake.path() + "/texts";
    const std::string sizes = fake.path() + "/sizes";
    write_file(fake_git(fake.path(), "cat-file"),
               "#!/bin/sh\ncase \" $* \" in\n  *\" --batch \"*) tee -a '" + texts + "' | '" +
                   program + "' \"$@\"\n  exit ;;\n  *\" --batch-check \"*) tee -a '" + sizes +
                   "' | '" + program + "' \"$@\"\n  exit ;;\nesac\nexec '" + program +
                   "' \"$@\"\n");
    const PathVariable path(
        {fake.path(), program.substr(0, program.find_last_of('/')), "/usr/bin", "/bin"});
    const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
    const Uncommitted change = read_change(repo).value_or(Uncommitted{});
    const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
    std::vector<std::string> rows{};
    for (const FileText& text : read_files(repo, change, files).value_or(std::vector<FileText>{})) {
      rows.push_back(text.old_text + "|" + text.new_text + "|" + std::to_string(text.new_bytes));
    }
    CHECK(rows ==
          std::vector<std::string>{"||0", old + "|edited\n|7", "|added\n|6", "||5", "b\n||0"});
    CHECK(run_git(folder.path(), {"-c", "alias.x=!cat '" + texts + "'", "x"}).out ==
          id_of(folder.path(), change.tree + ":a.txt") + id_of(folder.path(), "HEAD:a.txt") +
              id_of(folder.path(), change.tree + ":added.txt") +
              id_of(folder.path(), "HEAD:sub/b.txt"));
    CHECK(run_git(folder.path(), {"-c", "alias.x=!cat '" + sizes + "'", "x"}).out ==
          id_of(folder.path(), change.tree + ":a.txt") +
              id_of(folder.path(), change.tree + ":added.txt") +
              id_of(folder.path(), change.tree + ":data.bin"));
  }
}
}
