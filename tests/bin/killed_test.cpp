#include <doctest/doctest.h>

#include <chrono>
#include <string>

#include "check/check.hpp"
#include "check/shell.hpp"
#include "core/base.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "programs.hpp"

namespace pickygit {
namespace {
Folder changed_file() {
  Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  committed(repo.path(), "base");
  write_file(repo.path() + "/a.txt", "a\nmore\n");
  return repo;
}

Command apply_in(const Folder& repo, const Folder& logs) {
  return {.args = {programs().unit, "--no-intro", "--no-skip",
                   "--test-case=a pickygit of its own applies the plan"},
          .folder = repo.path(),
          .env = {"PICKYGIT_TEST_REPO=" + repo.path()},
          .log = logs.path() + "/log"};
}

void killed_in(const std::string& hook, const std::string& text, const Folder& repo) {
  const Folder logs = temp_folder();
  const std::string started = repo.path() + "/.git/started";
  const std::string path = repo.path() + "/.git/hooks/" + hook;
  make_script(path, "#!/bin/sh\n" + text + "echo x > '" + started + "'\nsleep 100\n");
  {
    Result<Program> child = start(apply_in(repo, logs));
    REQUIRE(child);
    CHECK_MESSAGE(soon([&started] { return path_exists(started); }),
                  file_text(logs.path() + "/log"));
    CHECK(!child->wait(std::chrono::milliseconds(0)));
  }
  remove_file(path);
}
}

TEST_CASE("a pickygit killed while it prepares leaves no lock that stops the next one") {
  const Folder repo = changed_file();
  const std::string head = said(repo.path(), {"rev-parse", "HEAD"});
  killed_in("commit-msg", "", repo);
  CHECK(said(repo.path(), {"rev-parse", "HEAD"}) == head);
  const Folder logs = temp_folder();
  CHECK_MESSAGE(code_of(apply_in(repo, logs)) == 0, file_text(logs.path() + "/log"));
  CHECK(said(repo.path(), {"rev-parse", "HEAD~1"}) == head);
  CHECK(said(repo.path(), {"status", "--porcelain"}).empty());
}

TEST_CASE("a pickygit killed after the branch moved is finished by the next one, which says so") {
  const Folder repo = changed_file();
  const std::string head = said(repo.path(), {"rev-parse", "HEAD"});
  killed_in("reference-transaction", "[ \"$1\" = committed ] && grep -q refs/heads/ || exit 0\n",
            repo);
  CHECK(said(repo.path(), {"rev-parse", "HEAD~1"}) == head);
  CHECK(!said(repo.path(), {"status", "--porcelain"}).empty());
  const Ran next = run_program({programs().pickygit}, repo.path());
  CHECK(next.status == 0);
  CHECK(next.err == "pickygit: finished an apply that was broken off; your files are untouched\n");
  CHECK(said(repo.path(), {"status", "--porcelain"}).empty());
  CHECK(file_text(repo.path() + "/a.txt") == "a\nmore\n");
}
}
