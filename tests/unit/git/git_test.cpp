#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
TEST_CASE("git 2.36 and newer pass the version check, older git fails it") {
  CHECK(check_version("git version 2.36.0\n"));
  CHECK(check_version("git version 2.36.0"));
  CHECK(check_version("git version 2.36.0.windows.1\n"));
  CHECK(check_version("git version 2.100.2\n"));
  CHECK(check_version("git version 3.0.0\n"));
  CHECK(check_version("git version 2.47.1\n"));
  CHECK(check_version("git version 2.58.0\n"));
  CHECK(check_version("git version 2.39.5\n"));
  CHECK(check_version("git version 2.36x0\n"));
  CHECK(check_version("git version 3.x\n"));
  CHECK(usage_error(check_version("git version 2.35.9")) ==
        "git 2.36 or newer is needed, found 2.35.9");
  CHECK(usage_error(check_version(std::string_view("git version 2.359", 16))) ==
        "git 2.36 or newer is needed, found 2.35");
  CHECK(usage_error(check_version("git version 1.40.0\n")) ==
        "git 2.36 or newer is needed, found 1.40.0");
  CHECK(usage_error(check_version("git version 2.9.5\n")) ==
        "git 2.36 or newer is needed, found 2.9.5");
  CHECK(usage_error(check_version("git version x.40\n")) ==
        "git 2.36 or newer is needed, found x.40");
  CHECK(usage_error(check_version("git")) == "git 2.36 or newer is needed, found ");
  CHECK(usage_error(check_version("")) == "git 2.36 or newer is needed, found ");
}

TEST_CASE("a run returns git's exact stdout") {
  const Folder repo = fixture("states/basic");
  CHECK(git_in(repo.path()).run({"cat-file", "-p", "HEAD:a.txt"}) ==
        "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n");
}

TEST_CASE("a failing run names the subcommand and git's first fatal or error line") {
  const Folder repo = fixture("states/basic");
  CHECK(run_git(repo.path(), {"tag", "main"}).status == 0);
  const Git git = git_in(repo.path());
  CHECK(usage_error(git.run({"rev-parse", "--verify", "main~5"})) ==
        "git rev-parse failed: fatal: Needed a single revision");
  CHECK(usage_error(git.run({"-c", "core.quotePath=false", "rev-parse", "--verify", "main~5"})) ==
        "git rev-parse failed: fatal: Needed a single revision");
  CHECK(usage_error(git.run({"checkout", "main~5"})) ==
        "git checkout failed: error: pathspec 'main~5' did not match any file(s) known to git");
  CHECK(usage_error(git.run({"cat-file"})) ==
        "git cat-file failed: usage: git cat-file <type> <object>");
  CHECK(usage_error(git.run({"rev-parse", "--verify", "--quiet", "nope"})) ==
        "git rev-parse failed: ");
  CHECK(git.run({"rev-parse", "main"}) ==
        run_git(repo.path(), {"rev-parse", "refs/heads/main"}).out);
}

TEST_CASE("only a line that starts with fatal: or error: and a space is git's error line") {
  const Folder folder = temp_folder();
  if (posix()) {
    const Git git = git_in(folder.path());
    CHECK(usage_error(git.run({"-c", "alias.x=!echo error >&2; echo 'fatal: real' >&2; exit 1",
                               "x"})) == "git x failed: fatal: real");
    CHECK(usage_error(git.run({"-c", "alias.x=!echo fatal:x >&2; echo 'error: real' >&2; exit 1",
                               "x"})) == "git x failed: error: real");
    CHECK(usage_error(git.run({"-c", "alias.x=!echo error:x >&2; echo 'fatal: real' >&2; exit 1",
                               "x"})) == "git x failed: fatal: real");
    CHECK(usage_error(
              git.run({"-c", "alias.x=!echo 'see fatal: here' >&2; echo 'error: real' >&2; exit 1",
                       "x"})) == "git x failed: error: real");
    CHECK(usage_error(
              git.run({"-c", "alias.x=!echo 'see error: here' >&2; echo 'fatal: real' >&2; exit 1",
                       "x"})) == "git x failed: fatal: real");
  }
}

TEST_CASE("a run that cannot start git fails with the system's reason") {
  const Folder repo = fixture("states/basic");
  const Git git{git_in(repo.path()).program, repo.path() + "/missing"};
  constexpr int bad_directory = 267;
  const std::error_code reason(
      posix() ? static_cast<int>(std::errc::no_such_file_or_directory) : bad_directory,
      std::system_category());
  CHECK(usage_error(git.run({"status"})) == "git status failed: " + reason.message());
}

TEST_CASE("a run's index file and its error log are each the run's own") {
  const Folder repo = fixture("states/basic");
  const Git git = git_in(repo.path());
  const std::string own = repo.path() + "/.git/private.index";
  const std::string log = repo.path() + "/.git/private.log";
  const std::vector<std::string> index{"rev-parse", "--git-path", "index"};
  CHECK(usage_error(
            git.run({"ls-files", "--error-unmatch", "nope"}, {}, {.file = own, .log = log})) ==
        "git ls-files failed: error: pathspec 'nope' did not match any file(s) known to git");
  CHECK(usage_error(git.run({"rev-parse", "--verify", "--quiet", "nope"}, {},
                            {.file = own, .log = log})) == "git rev-parse failed: ");
  CHECK(git.run(index, {}, {.file = own, .log = {}}) == own + "\n");
  CHECK(git.run(index, {}, {.file = {}, .log = log}) == ".git/index\n");
  CHECK(usage_error(git.run({"rev-parse", "--verify", "nope"}, {}, {.file = {}, .log = log})) ==
        "git rev-parse failed: fatal: Needed a single revision");
  CHECK(file_text(log).empty());
}

TEST_CASE("input reaches git's stdin") {
  const Folder repo = temp_folder();
  CHECK(git_in(repo.path()).run({"hash-object", "--stdin"}, "hello\n") ==
        "ce013625030ba8dba906f756967f9e9ca394464a\n");
  CHECK(git_in(repo.path()).run({"hash-object", "--stdin"}, "x") ==
        "c1b0730e0133447badcfd47fd144e254807b06e1\n");
}

TEST_CASE("git never sees an inherited GIT_INDEX_FILE or GIT_DIFF_OPTS, and they stay set") {
  const Folder repo = fixture("states/basic");
  const Git git = git_in(repo.path());
  const std::vector<std::string> index{"rev-parse", "--git-path", "index"};
  const std::string own = repo.path() + "/.git/private.index";
  const std::string other = repo.path() + "/.git/other.index";
  CHECK(set_variable("GIT_INDEX_FILE", other));
  CHECK(set_variable("GIT_DIFF_OPTS", "-u12"));
  CHECK(git.run(index) == ".git/index\n");
  CHECK(git.run(index, {}, {.file = own, .log = {}}) == own + "\n");
  CHECK(run_git(repo.path(), index).out == other + "\n");
  CHECK(remove_variable("GIT_INDEX_FILE"));
  CHECK(run_git(repo.path(), {"diff"}).out ==
        "diff --git a/a.txt b/a.txt\n"
        "index 0ff3bbb..6c69c71 100644\n"
        "--- a/a.txt\n"
        "+++ b/a.txt\n"
        "@@ -1,20 +1,20 @@\n"
        " 1\n 2\n 3\n 4\n 5\n 6\n 7\n 8\n 9\n-10\n+ten\n"
        " 11\n 12\n 13\n 14\n 15\n 16\n 17\n 18\n 19\n 20\n");
  CHECK(git.run({"diff", "--no-color", "--no-ext-diff", "--full-index"}) ==
        "diff --git a/a.txt b/a.txt\n"
        "index 0ff3bbb9c8bba2291654cd64067fa417ff54c508..6c69c71ba46ca288c1a04df59bbbdc8f0d66908f "
        "100644\n"
        "--- a/a.txt\n"
        "+++ b/a.txt\n"
        "@@ -7,7 +7,7 @@\n"
        " 7\n 8\n 9\n-10\n+ten\n 11\n 12\n 13\n");
  CHECK(remove_variable("GIT_DIFF_OPTS"));
}

TEST_CASE("git is the first git in an absolute folder on PATH") {
  const Folder empty = temp_folder();
  const std::string program = git_in(empty.path()).program;
  const std::string folder = program.substr(0, program.find_last_of("/\\"));
  {
    const PathVariable path({empty.path(), folder});
    CHECK(git_in(empty.path()).program == program);
  }
  for (const std::string& only : {empty.path(), relative_to_here(folder)}) {
    const PathVariable path({only});
    CHECK(usage_error(find_git(empty.path())) == "git not found");
  }
  const PathVariable path(std::vector<std::string>{});
  CHECK(remove_variable("PATH"));
  CHECK(usage_error(find_git(empty.path())) == "git not found");
}

TEST_CASE("a folder named git on PATH is passed over") {
  const Folder folder = temp_folder();
  const std::string program = git_in(folder.path()).program;
  write_file(folder.path() + (posix() ? "/git/x" : "/git.exe/x"), "");
  const PathVariable path({folder.path(), program.substr(0, program.find_last_of("/\\"))});
  CHECK(git_in(folder.path()).program == program);
}

TEST_CASE("the first git on PATH must be 2.36 or newer") {
  const Folder repo = fixture("states/old_git");
  const std::string program = git_in(repo.path()).program;
  const PathVariable path({repo.path(), program.substr(0, program.find_last_of("/\\"))});
  const Result<Git> found = find_git(repo.path());
  if (posix()) {
    CHECK(usage_error(found) == "git 2.36 or newer is needed, found 2.35.9");
  } else {
    CHECK(found.value_or(Git{}).program == program);
  }
}

TEST_CASE("a first git on PATH that cannot start ends the search") {
  const Folder folder = temp_folder();
  const std::string program = git_in(folder.path()).program;
  write_file(folder.path() + (posix() ? "/git" : "/git.exe"), "");
  const PathVariable path({folder.path(), program.substr(0, program.find_last_of("/\\"))});
  constexpr int bad_exe_format = 193;
  const std::error_code reason(
      posix() ? static_cast<int>(std::errc::permission_denied) : bad_exe_format,
      std::system_category());
  CHECK(usage_error(find_git(folder.path())) == "git version failed: " + reason.message());
}

TEST_CASE("git's messages are pinned to English, and the user's locale reaches what git runs") {
  const Folder folder = temp_folder();
  CHECK(set_variable("LC_ALL", "de_DE.UTF-8"));
  CHECK(set_variable("LANGUAGE", "de"));
  CHECK(git_in(folder.path()).run({"-c", "alias.locale=!echo $LC_ALL $LANGUAGE", "locale"}) ==
        "de_DE.UTF-8 C\n");
  CHECK(run_git(folder.path(), {"-c", "alias.locale=!echo $LANGUAGE", "locale"}).out == "de\n");
  CHECK(remove_variable("LC_ALL"));
  CHECK(remove_variable("LANGUAGE"));
}

TEST_CASE("git sees fsmonitor and auto maintenance off over the repo's own settings") {
  const Folder repo = fixture("states/basic");
  CHECK(run_git(repo.path(), {"config", "core.fsmonitor", "true"}).status == 0);
  CHECK(run_git(repo.path(), {"config", "maintenance.auto", "true"}).status == 0);
  const Git git = git_in(repo.path());
  CHECK(git.run({"config", "core.fsmonitor"}) == "false\n");
  CHECK(git.run({"config", "maintenance.auto"}) == "false\n");
}

TEST_CASE("an empty argument to git is a bug" * doctest::skip()) {
  const Folder repo = temp_folder();
  CHECK(!git_in(repo.path()).run({"rev-parse", ""}));
}

TEST_CASE("states/basic leaves its last commit uncommitted") {
  const Folder repo = fixture("states/basic");
  CHECK(run_git(repo.path(), {"symbolic-ref", "HEAD"}).out == "refs/heads/main\n");
  CHECK(run_git(repo.path(), {"log", "--format=%s"}).out == "one\n");
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == " M a.txt\n");
}

TEST_CASE("states/unborn leaves an unborn branch with its files untracked") {
  const Folder repo = fixture("states/unborn");
  CHECK(run_git(repo.path(), {"symbolic-ref", "HEAD"}).out == "refs/heads/main\n");
  CHECK(run_git(repo.path(), {"rev-parse", "--verify", "--quiet", "HEAD"}).status == 1);
  CHECK(run_git(repo.path(), {"status", "--porcelain", "--untracked-files=all"}).out ==
        "?? a.txt\n?? sub/b.txt\n");
}

TEST_CASE("a git that exits 0 before it reads its input fails the run") {
  const Folder folder = temp_folder();
  if (posix()) {
    const std::string script = fake_git(folder.path(), "hash-object");
    write_file(script, "#!/bin/sh\nexit 0\n");
    const Git git{script, folder.path()};
    CHECK(usage_error(git.run({"hash-object", "--stdin"}, std::string(100000, 'x'))) ==
          "git hash-object failed: Broken pipe");
  }
}

TEST_CASE("a git that exits before it reads its input fails the run with its own line") {
  const Folder folder = temp_folder();
  if (posix()) {
    const Git git{fake_git(folder.path(), "hash-object"), folder.path()};
    CHECK(usage_error(git.run({"hash-object", "--stdin"}, std::string(100000, 'x'))) ==
          "git hash-object failed: fatal: the test stops hash-object");
  }
}

TEST_CASE("an exchange gives each request its answer, a missing object too") {
  const Folder repo = fixture("states/basic");
  const Git git = git_in(repo.path());
  CHECK(git.exchange({"cat-file", "--batch"}, {"HEAD:sub/b.txt\n", "HEAD:nope\n", "HEAD:a.txt\n"},
                     Answer::object) ==
        std::vector<std::string>{
            "61780798228d17af2d34fce4cfbdf35556832472 blob 2\nb\n\n", "HEAD:nope missing\n",
            "0ff3bbb9c8bba2291654cd64067fa417ff54c508 blob 51\n"
            "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n\n"});
  CHECK(git.exchange({"check-attr", "-z", "--stdin", "filter"}, {std::string("a.txt\0", 6)},
                     Answer::attribute) ==
        std::vector<std::string>{std::string("a.txt\0filter\0unspecified\0", 25)});
  CHECK(usage_error(git.exchange({"cat-file", "--nope"}, {}, Answer::object)) ==
        "git cat-file failed: error: unknown option `nope'");
}

TEST_CASE("an exchange of more answers than a pipe holds finishes") {
  const Folder repo = fixture("states/basic");
  std::vector<std::string> paths{};
  std::vector<std::string> answers{};
  for (int at = 0; at < 5000; ++at) {
    paths.push_back("some/longer/folder/name/file" + std::to_string(at) + ".txt" + '\0');
    answers.push_back(paths.back() + std::string("filter\0unspecified\0", 19));
  }
  CHECK(git_in(repo.path())
            .exchange({"check-attr", "-z", "--stdin", "filter"}, paths, Answer::attribute) ==
        answers);
}

TEST_CASE("an attribute answer longer than one read arrives whole") {
  const Folder repo = fixture("states/basic");
  const std::string path = std::string(20000, 'a') + '\0';
  CHECK(git_in(repo.path())
            .exchange({"check-attr", "-z", "--stdin", "filter"}, {path}, Answer::attribute) ==
        std::vector<std::string>{path + std::string("filter\0unspecified\0", 19)});
}

TEST_CASE("an exchange whose git cannot start fails with the start's reason") {
  const Folder repo = fixture("states/basic");
  const Git git{git_in(repo.path()).program, repo.path() + "/missing"};
  const std::string started = usage_error(git.run({"cat-file", "--batch"}));
  CHECK(started != "git cat-file failed: Broken pipe");
  CHECK(usage_error(git.exchange({"cat-file", "--batch"}, {"HEAD\n", "HEAD\n"}, Answer::object)) ==
        started);
}

TEST_CASE("an exchange answer longer than one read arrives whole") {
  const Folder repo = fixture("states/basic");
  const Git git = git_in(repo.path());
  const std::string text(100000, 'x');
  const std::string id = git.run({"hash-object", "-w", "--stdin"}, text).value_or("");
  CHECK(git.exchange({"cat-file", "--batch"}, {id}, Answer::object) ==
        std::vector<std::string>{id.substr(0, id.size() - 1) + " blob 100000\n" + text + "\n"});
}

TEST_CASE("an exchange request of 4096 bytes gets its answer") {
  const Folder repo = fixture("states/basic");
  const std::string name = "HEAD:" + std::string(4090, 'a');
  CHECK(git_in(repo.path()).exchange({"cat-file", "--batch"}, {name + "\n"}, Answer::object) ==
        std::vector<std::string>{name + " missing\n"});
}

TEST_CASE("a git that exits as cat-file or check-attr starts fails the read with its own line") {
  for (const std::string_view stop : {"cat-file", "check-attr"}) {
    const Folder folder = fixture("states/basic");
    const Folder fake = temp_folder();
    const std::string program = git_in(folder.path()).program;
    if (posix()) {
      const std::string script = fake_git(fake.path(), stop);
      const PathVariable path({fake.path(), program.substr(0, program.find_last_of('/'))});
      const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
      CHECK(repo.git.program == script);
      const Uncommitted change = read_change(repo).value_or(Uncommitted{});
      const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
      CHECK(usage_error(read_files(repo, change, files)) ==
            "git " + std::string(stop) + " failed: fatal: the test stops " + std::string(stop));
    }
  }
}

TEST_CASE("git never sees an inherited GIT_FLUSH") {
  const Folder repo = temp_folder();
  if (posix()) {
    CHECK(set_variable("GIT_FLUSH", "0"));
    CHECK(git_in(repo.path()).run({"-c", "alias.flush=!echo ${GIT_FLUSH-unset}", "flush"}) ==
          "unset\n");
    CHECK(remove_variable("GIT_FLUSH"));
  }
}

TEST_CASE("an answer missing or cut short fails while a process git left keeps writing to stderr") {
  const Folder folder = temp_folder();
  if (posix()) {
    const std::string left =
        "(exec 1>&-; for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do echo e >&2; "
        "sleep 0.05; done) &";
    for (const std::string_view header : {"", "printf 'a blob 1\\n'; "}) {
      CHECK(usage_error(git_in(folder.path())
                            .exchange({"-c", "alias.x=!read r; " + std::string(header) + left, "x"},
                                      {"r\n"}, Answer::object)) == "git x failed: Broken pipe");
    }
  }
}

TEST_CASE("an answer that does not come within the read bound fails the exchange") {
  const Folder folder = temp_folder();
  if (posix()) {
    const std::string stderr_only =
        "i=0; while [ $i -lt 1000000 ]; do echo e; i=$((i+1)); done >&2 & cat >/dev/null; kill $!";
    for (const std::string_view header : {"", "printf 'a blob 1\\n'; "}) {
      CHECK(usage_error(git_in(folder.path())
                            .exchange({"-c", "alias.x=!" + std::string(header) + stderr_only, "x"},
                                      {"r\n"}, Answer::object)) == "git x failed: Protocol error");
    }
  }
}
}
