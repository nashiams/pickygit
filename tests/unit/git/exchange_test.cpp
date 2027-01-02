#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/change/cobra.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
std::string line_of(char letter, std::size_t size) { return std::string(size - 1, letter) + "\n"; }

const std::string go_mod = "4a6fda792ebfe253b37b208e110b79ab78c5bc49\n";

std::string id_of(const std::string& folder, const std::string& name) {
  return run_git(folder, {"rev-parse", name}).out;
}
}

TEST_CASE("a blob longer than a pipe holds arrives whole between short ones asked with it") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  const std::string text = line_of('x', 300000);
  const std::string id = git.run({"hash-object", "-w", "--stdin"}, text).value_or("");
  const std::string small =
      "4a6fda792ebfe253b37b208e110b79ab78c5bc49 blob 194\n" + cobra_go_mod + "\n";
  CHECK(
      git.exchange({"cat-file", "--batch"}, {go_mod, id, "HEAD:nope\n", go_mod}, Answer::object) ==
      std::vector<std::string>{small, id.substr(0, id.size() - 1) + " blob 300000\n" + text + "\n",
                               "HEAD:nope missing\n", small});
}

TEST_CASE("a line answer is one line, whatever size the object it names") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  const std::string id =
      git.run({"hash-object", "-w", "--stdin"}, line_of('x', 300000)).value_or("");
  const std::string small = "4a6fda792ebfe253b37b208e110b79ab78c5bc49 blob 194\n";
  CHECK(git.exchange({"cat-file", "--batch-check"}, {go_mod, id, "HEAD:nope\n", go_mod},
                     Answer::line) ==
        std::vector<std::string>{small, id.substr(0, id.size() - 1) + " blob 300000\n",
                                 "HEAD:nope missing\n", small});
}

TEST_CASE("one git gives contents and sizes in the order they are asked for") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  const std::string line = "4a6fda792ebfe253b37b208e110b79ab78c5bc49 blob 194\n";
  const std::string whole = line + cobra_go_mod + "\n";
  CHECK(git.exchange({"cat-file", "--batch-command"},
                     {"contents " + go_mod, "info " + go_mod, "info HEAD:nope\n",
                      "contents HEAD:nope\n", "contents " + go_mod, "info " + go_mod},
                     Answer::object) == std::vector<std::string>{whole, line, "HEAD:nope missing\n",
                                                                 "HEAD:nope missing\n", whole,
                                                                 line});
}

TEST_CASE("a path of 5000 bytes gets its answer between short paths") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  write_file(repo.path() + "/.git/info/attributes", "a filter=\nb filter=lfs\n");
  const std::string path(5000, 'p');
  const std::string nul(1, '\0');
  const std::string filter = nul + "filter" + nul;
  CHECK(git_in(repo.path())
            .exchange({"check-attr", "-z", "--stdin", "filter"},
                      {"a" + nul, "b" + nul, path + nul, "info b" + nul, "a" + nul},
                      Answer::attribute) ==
        std::vector<std::string>{"a" + filter + nul, "b" + filter + "lfs" + nul,
                                 path + filter + "unspecified" + nul,
                                 "info b" + filter + "unspecified" + nul, "a" + filter + nul});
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

TEST_CASE("an answer that is wrong or missing names what was asked, in 200 plain letters at most" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Git git = git_in(folder.path());
  const auto said = [&git](const std::string& script, const std::vector<std::string>& requests,
                           Answer answer) {
    return usage_error(git.exchange({"-c", "alias.x=!" + script, "x"}, requests, answer));
  };
  const std::string asked = "git x failed: unexpected answer for ";
  const std::string other = "cat >/dev/null; echo b missing";
  CHECK(said(other, {"a\n"}, Answer::object) == asked + "a");
  CHECK(said(other, {"a \x1b[31m\n"}, Answer::object) == asked + "a ");
  CHECK(said(other, {"a\x7f\n"}, Answer::object) == asked + "a");
  CHECK(said(other, {std::string(201, '~') + "\n"}, Answer::object) ==
        asked + std::string(200, '~'));
  CHECK(said("cat >/dev/null; echo a missing", {"a\n", "c\n"}, Answer::object) == asked + "c");
  CHECK(said("cat >/dev/null; printf a", {std::string("a\0", 2)}, Answer::attribute) ==
        asked + "a");
  CHECK(usage_error(git.exchange({"-c", "alias.x=!" + other + " #", "x", "--batch-command"},
                                 {"info a\n"}, Answer::object)) == asked + "a");
}

TEST_CASE("git is asked for each stored side's text unless binary, and each new side's size" *
          doctest::skip(!posix())) {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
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
  remove_file(folder.path() + "/go.mod");
  const std::string program = git_in(folder.path()).program;
  const std::string asked = fake.path() + "/asked";
  write_file(fake_git(fake.path(), "cat-file"),
             "#!/bin/sh\ncase \" $* \" in\n  *\" cat-file \"*) tee -a '" + asked + "' | '" +
                 program + "' \"$@\"\n  exit ;;\nesac\nexec '" + program + "' \"$@\"\n");
  const Variables path({{"PATH", joined({fake.path(), program.substr(0, program.find_last_of('/')),
                                         "/usr/bin", "/bin"})}});
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change = read_change(repo).value_or(Uncommitted{});
  const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
  std::vector<std::string> rows{};
  for (const FileText& text : read_files(repo, change, files).value_or(std::vector<FileText>{})) {
    rows.push_back(text.old_text + "|" + text.new_text + "|" + std::to_string(text.new_bytes));
  }
  CHECK(rows == std::vector<std::string>{"||0", "|added\n|6", old + "|edited\n|7", "||5",
                                         cobra_go_mod + "||0"});
  CHECK(run_git(folder.path(), {"-c", "alias.x=!cat '" + asked + "'", "x"}).out ==
        "contents " + id_of(folder.path(), change.tree + ":added.txt") + "contents " +
            id_of(folder.path(), change.tree + ":command_win.go") + "contents " +
            id_of(folder.path(), "HEAD:command_win.go") + "info " +
            id_of(folder.path(), change.tree + ":data.bin") + "contents " +
            id_of(folder.path(), "HEAD:go.mod"));
}

TEST_CASE("an old text git lacks is read as empty, a new size that is no number fails the read" *
          doctest::skip(!posix())) {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder fake = temp_folder();
  CHECK(run_git(folder.path(), {"add", "-A"}).status == 0);
  CHECK(run_git(folder.path(), {"commit", "-q", "-m", "all"}).status == 0);
  write_file(folder.path() + "/command_win.go", "edited\n");
  const std::string program = git_in(folder.path()).program;
  const std::string script = fake_git(fake.path(), "cat-file");
  const Variables path({{"PATH", joined({fake.path(), program.substr(0, program.find_last_of('/')),
                                         "/usr/bin", "/bin"})}});
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change = read_change(repo).value_or(Uncommitted{});
  const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
  const auto answered = [&](const std::string& answer) {
    write_file(script, "#!/bin/sh\ncase \" $* \" in\n  *\" --batch-command \"*) " + answer +
                           "\n  exit ;;\nesac\nexec '" + program + "' \"$@\"\n");
    return read_files(repo, change, files);
  };
  const std::vector<FileText> read =
      answered("read -r a b; echo \"$b blob 7\nedited\n\"; read -r a b; echo \"$b missing\"")
          .value_or(std::vector<FileText>{});
  REQUIRE(read.size() == 1);
  CHECK(read[0].old_text + "|" + read[0].new_text + std::to_string(read[0].new_bytes) ==
        "|edited\n7");
  CHECK(usage_error(answered("while read -r verb id; do echo \"$id blob many\"; done")) ==
        "git cat-file failed: " +
            id_of(folder.path(), change.tree + ":command_win.go").substr(0, 40) + " blob many");
}
}
