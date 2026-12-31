#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change/cobra.hpp"
#include "git/git.hpp"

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
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(git_in(repo.path()).run({"cat-file", "-p", "HEAD:go.mod"}) == cobra_go_mod);
}

TEST_CASE("a failing run names the subcommand and git's first fatal or error line") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  CHECK(usage_error(git.run({"rev-parse", "--verify", "HEAD~1000"})) ==
        "git rev-parse failed: fatal: Needed a single revision");
  CHECK(
      usage_error(git.run({"-c", "core.quotePath=false", "rev-parse", "--verify", "HEAD~1000"})) ==
      "git rev-parse failed: fatal: Needed a single revision");
  CHECK(usage_error(git.run({"checkout", "HEAD~1000"})) ==
        "git checkout failed: error: pathspec 'HEAD~1000' did not match any file(s) known to git");
  CHECK(usage_error(git.run({"cat-file"})) ==
        "git cat-file failed: usage: git cat-file <type> <object>");
  CHECK(run_git(repo.path(), {"branch", "twin"}).status == 0);
  CHECK(run_git(repo.path(), {"tag", "twin"}).status == 0);
  CHECK(usage_error(git.run({"rev-parse", "--verify", "twin~1000"})) ==
        "git rev-parse failed: fatal: Needed a single revision");
  CHECK(usage_error(git.run({"rev-parse", "--verify", "--quiet", "nope"})) ==
        "git rev-parse failed: ");
  CHECK(git.run({"rev-parse", "HEAD"}) == "db3ddb5cf4968b320ea21f6ee5c2d2202a2e7b22\n");
}

TEST_CASE("only a line that starts with fatal: or error: and a space is git's error line" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Git git = git_in(folder.path());
  CHECK(usage_error(git.run({"-c", "alias.x=!echo error >&2; echo 'fatal: real' >&2; exit 1",
                             "x"})) == "git x failed: fatal: real");
  CHECK(usage_error(git.run({"-c", "alias.x=!echo fatal:x >&2; echo 'error: real' >&2; exit 1",
                             "x"})) == "git x failed: error: real");
  CHECK(usage_error(git.run({"-c", "alias.x=!echo error:x >&2; echo 'fatal: real' >&2; exit 1",
                             "x"})) == "git x failed: fatal: real");
  CHECK(usage_error(git.run(
            {"-c", "alias.x=!echo 'see fatal: here' >&2; echo 'error: real' >&2; exit 1", "x"})) ==
        "git x failed: error: real");
  CHECK(usage_error(git.run(
            {"-c", "alias.x=!echo 'see error: here' >&2; echo 'fatal: real' >&2; exit 1", "x"})) ==
        "git x failed: fatal: real");
}

TEST_CASE("a run that cannot start git fails with the system's reason") {
  const Folder repo = temp_folder();
  const Git git{git_in(repo.path()).program, repo.path() + "/missing"};
  constexpr int bad_directory = 267;
  const std::error_code reason(
      posix() ? static_cast<int>(std::errc::no_such_file_or_directory) : bad_directory,
      std::system_category());
  CHECK(usage_error(git.run({"status"})) == "git status failed: " + reason.message());
}

TEST_CASE("a run's index file and its error log are each the run's own") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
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

TEST_CASE(
    "git gets LANGUAGE=C and the run's own index, never GIT_DIFF_OPTS or GIT_FLUSH, while "
    "the user's own git sees the user's values") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  const std::vector<std::string> index{"rev-parse", "--git-path", "index"};
  const std::vector<std::string> seen{
      "-c", "alias.seen=!echo $LANGUAGE ${GIT_DIFF_OPTS-unset} ${GIT_FLUSH-unset}", "seen"};
  const std::string own = repo.path() + "/.git/private.index";
  const std::string other = repo.path() + "/.git/other.index";
  const std::string index_name = posix() ? "GIT_INDEX_FILE" : "git_index_file";
  CHECK(set_environment("LANGUAGE", "de"));
  CHECK(set_environment(index_name, other));
  CHECK(set_environment("GIT_DIFF_OPTS", "-u0"));
  CHECK(set_environment("GIT_FLUSH", "0"));
  CHECK(git.run(seen) == "C unset unset\n");
  CHECK(git.run(index) == ".git/index\n");
  CHECK(git.run(index, {}, {.file = own, .log = {}}) == own + "\n");
  CHECK(run_git(repo.path(), seen).out == "de -u0 0\n");
  CHECK(run_git(repo.path(), index).out == other + "\n");
  CHECK(remove_environment(index_name));
  CHECK(run_git(repo.path(), {"diff", "--", ".github/workflows/test.yml"}).out ==
        "diff --git a/.github/workflows/test.yml b/.github/workflows/test.yml\n"
        "index 2904bf0..f6a3111 100644\n"
        "--- a/.github/workflows/test.yml\n"
        "+++ b/.github/workflows/test.yml\n"
        "@@ -50 +50 @@ jobs:\n"
        "-      - uses: golangci/golangci-lint-action@v4.0.0\n"
        "+      - uses: golangci/golangci-lint-action@v8.0.0\n");
  CHECK(git.run({"diff", "--no-color", "--no-ext-diff", "--full-index", "--",
                 ".github/workflows/test.yml"}) ==
        "diff --git a/.github/workflows/test.yml b/.github/workflows/test.yml\n"
        "index 2904bf0e4a219074e23f5bc8d9bcadb06b213632..f6a3111bccb942946d5a26b88d59d99872dfed7b "
        "100644\n"
        "--- a/.github/workflows/test.yml\n"
        "+++ b/.github/workflows/test.yml\n"
        "@@ -47,7 +47,7 @@ jobs:\n"
        "           check-latest: true\n"
        "           cache: true\n"
        " \n"
        "-      - uses: golangci/golangci-lint-action@v4.0.0\n"
        "+      - uses: golangci/golangci-lint-action@v8.0.0\n"
        "         with:\n"
        "           version: latest\n"
        "           args: --verbose\n");
  CHECK(remove_environment("GIT_DIFF_OPTS"));
  CHECK(remove_environment("GIT_FLUSH"));
  CHECK(remove_environment("LANGUAGE"));
}

TEST_CASE("git is the first git in an absolute folder on PATH") {
  const Folder empty = temp_folder();
  const std::string program = git_in(empty.path()).program;
  const std::string folder = program.substr(0, program.find_last_of("/\\"));
  {
    const Variables path({{"PATH", joined({empty.path(), folder})}});
    CHECK(git_in(empty.path()).program == program);
  }
  for (const std::string& only : {empty.path(), relative_to_here(folder)}) {
    const Variables path({{"PATH", joined({only})}});
    CHECK(usage_error(find_git(empty.path())) == "git not found");
  }
  const Variables path({{"PATH", joined(std::vector<std::string>{})}});
  CHECK(remove_environment("PATH"));
  CHECK(usage_error(find_git(empty.path())) == "git not found");
}

TEST_CASE("a folder named git on PATH is passed over") {
  const Folder folder = temp_folder();
  const std::string program = git_in(folder.path()).program;
  write_file(folder.path() + (posix() ? "/git/x" : "/git.exe/x"), "");
  const Variables path(
      {{"PATH", joined({folder.path(), program.substr(0, program.find_last_of("/\\"))})}});
  CHECK(git_in(folder.path()).program == program);
}

TEST_CASE("the first git on PATH must be 2.36 or newer") {
  const Folder folder = temp_folder();
  const std::string program = git_in(folder.path()).program;
  make_script(folder.path() + "/git", "#!/bin/sh\necho 'git version 2.35.9'\n");
  const Variables path(
      {{"PATH", joined({folder.path(), program.substr(0, program.find_last_of("/\\"))})}});
  const Result<Git> found = find_git(folder.path());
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
  const Variables path(
      {{"PATH", joined({folder.path(), program.substr(0, program.find_last_of("/\\"))})}});
  constexpr int bad_exe_format = 193;
  const std::error_code reason(
      posix() ? static_cast<int>(std::errc::permission_denied) : bad_exe_format,
      std::system_category());
  CHECK(usage_error(find_git(folder.path())) == "git version failed: " + reason.message());
}

TEST_CASE("git's messages are pinned to English, and the user's locale reaches what git runs") {
  const Folder folder = temp_folder();
  CHECK(set_environment("LC_ALL", "de_DE.UTF-8"));
  CHECK(set_environment("LANGUAGE", "de"));
  CHECK(git_in(folder.path()).run({"-c", "alias.locale=!echo $LC_ALL $LANGUAGE", "locale"}) ==
        "de_DE.UTF-8 C\n");
  CHECK(run_git(folder.path(), {"-c", "alias.locale=!echo $LANGUAGE", "locale"}).out == "de\n");
  CHECK(remove_environment("LC_ALL"));
  CHECK(remove_environment("LANGUAGE"));
}

TEST_CASE("git sees fsmonitor and auto maintenance off over the repo's own settings") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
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

TEST_CASE("a git that exits 0 before it reads its input fails the run" * doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const std::string script = fake_git(folder.path(), "hash-object");
  write_file(script, "#!/bin/sh\nexit 0\n");
  const Git git{script, folder.path()};
  CHECK(usage_error(git.run({"hash-object", "--stdin"}, std::string(100000, 'x'))) ==
        "git hash-object failed: Broken pipe");
}

TEST_CASE("a git that exits before it reads its input fails the run with its own line" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Git git{fake_git(folder.path(), "hash-object"), folder.path()};
  CHECK(usage_error(git.run({"hash-object", "--stdin"}, std::string(100000, 'x'))) ==
        "git hash-object failed: fatal: the test stops hash-object");
}

TEST_CASE("an exchange gives each request its answer, a missing object too") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  CHECK(git.exchange({"cat-file", "--batch"},
                     {"4a6fda792ebfe253b37b208e110b79ab78c5bc49\n", "HEAD:nope\n",
                      "94ec53068aa1b8cf45fe4c3af8c34f61207d0844\n"},
                     Answer::object) ==
        std::vector<std::string>{
            "4a6fda792ebfe253b37b208e110b79ab78c5bc49 blob 194\n" + cobra_go_mod + "\n",
            "HEAD:nope missing\n",
            "94ec53068aa1b8cf45fe4c3af8c34f61207d0844 blob 172\n"
            "Steve Francia <steve.francia@gmail.com>\n"
            "Bj\xc3\xb8rn Erik Pedersen <bjorn.erik.pedersen@gmail.com>\n"
            "Fabiano Franz <ffranz@redhat.com>                   <contact@fabianofranz.com>\n\n"});
  CHECK(git.exchange({"check-attr", "-z", "--stdin", "filter"}, {std::string("command.go\0", 11)},
                     Answer::attribute) ==
        std::vector<std::string>{std::string("command.go\0filter\0unspecified\0", 30)});
  CHECK(usage_error(git.exchange({"cat-file", "--nope"}, {}, Answer::object)) ==
        "git cat-file failed: error: unknown option `nope'");
}

TEST_CASE("an exchange of more answers than a pipe holds finishes") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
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
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string path = std::string(20000, 'a') + '\0';
  CHECK(git_in(repo.path())
            .exchange({"check-attr", "-z", "--stdin", "filter"}, {path}, Answer::attribute) ==
        std::vector<std::string>{path + std::string("filter\0unspecified\0", 19)});
}

TEST_CASE("an exchange whose git cannot start fails with the start's reason") {
  const Folder repo = temp_folder();
  const Git git{git_in(repo.path()).program, repo.path() + "/missing"};
  const std::string started = usage_error(git.run({"cat-file", "--batch"}));
  CHECK(started != "git cat-file failed: Broken pipe");
  CHECK(usage_error(git.exchange({"cat-file", "--batch"}, {"HEAD\n", "HEAD\n"}, Answer::object)) ==
        started);
}

TEST_CASE("an exchange answer longer than one read arrives whole") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  const std::string text(100000, 'x');
  const std::string id = git.run({"hash-object", "-w", "--stdin"}, text).value_or("");
  CHECK(git.exchange({"cat-file", "--batch"}, {id}, Answer::object) ==
        std::vector<std::string>{id.substr(0, id.size() - 1) + " blob 100000\n" + text + "\n"});
}

TEST_CASE("an exchange request of 4096 bytes gets its answer") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string name = "HEAD:" + std::string(4090, 'a');
  CHECK(git_in(repo.path()).exchange({"cat-file", "--batch"}, {name + "\n"}, Answer::object) ==
        std::vector<std::string>{name + " missing\n"});
}

TEST_CASE("a git that stops at any step of a plan fails it with that step's own line" *
          doctest::skip(!posix())) {
  const std::vector<std::pair<std::string, std::string>> steps{
      {"ls-files -u", "ls-files"},  {"add -A", "add"},
      {"write-tree", "write-tree"}, {"--histogram", "diff"},
      {"--show-current", "branch"}, {"--raw --numstat", "diff"},
      {"cat-file", "cat-file"},     {"check-attr", "check-attr"}};
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string program = git_in(folder.path()).program;
  for (const auto& [stop, command] : steps) {
    CAPTURE(stop);
    const Folder fake = temp_folder();
    const std::string script = fake_git(fake.path(), stop);
    const Variables path(
        {{"PATH", joined({fake.path(), program.substr(0, program.find_last_of('/'))})}});
    CHECK(find_git(folder.path()).value_or(Git{}).program == script);
    CHECK(usage_error(plan_uncommitted(folder.path())) ==
          "git " + command + " failed: fatal: the test stops " + stop);
  }
}

TEST_CASE("a git that stops at rev-parse HEAD plans every file as new, as an unborn branch does" *
          doctest::skip(!posix())) {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder fake = temp_folder();
  const std::string program = git_in(folder.path()).program;
  const std::string script = fake_git(fake.path(), "--verify HEAD");
  const Variables path(
      {{"PATH", joined({fake.path(), program.substr(0, program.find_last_of('/'))})}});
  CHECK(find_git(folder.path()).value_or(Git{}).program == script);
  const Session session = open_session(folder.path()).value_or(Session{});
  CHECK(session.history.now.base == "4b825dc642cb6eb9a060e54bf8d69288fbee4904");
  CHECK(session.history.now.tree == "2b02cf308a7b88e172b3e50f609fc32a3aa9bbce");
  CHECK(session.files.size() == 66);
}

TEST_CASE("an answer missing or cut short fails while a process git left keeps writing to stderr" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const std::string left =
      "(exec 1>&-; for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do echo e >&2; "
      "sleep 0.05; done) &";
  for (const std::string header : {"", "a blob 1"}) {
    CHECK(
        usage_error(git_in(folder.path())
                        .exchange({"-c", "alias.x=!read r; printf '" + header + "'; " + left, "x"},
                                  {"a\n"}, Answer::object)) ==
        "git x failed: unexpected answer for " + (header.empty() ? "a" : header));
  }
}

TEST_CASE("a git that fills stderr and stdout before it reads its requests still finishes" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const std::string filled =
      "alias.x=!head -c 300000 /dev/zero >&2; head -c 300000 /dev/zero | tr '\\0' b; cat";
  const std::string request = std::string(299999, 'b') + "\n";
  CHECK(git_in(folder.path()).exchange({"-c", filled, "x"}, {request}, Answer::line) ==
        std::vector<std::string>{std::string(300000, 'b') + request});
}
}
