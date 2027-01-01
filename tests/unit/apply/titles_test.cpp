#include <doctest/doctest.h>

#include <chrono>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "check/shell.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "prepared.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
Folder one_file() {
  Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  committed(repo.path(), "base");
  write_file(repo.path() + "/a.txt", "a\nmore\n");
  return repo;
}

std::vector<std::string> lines_after(const std::string& hook) {
  const Folder repo = one_file();
  hooked(repo.path(), "commit-msg", hook);
  const Preparation preparation = prepared(opened(repo.path()));
  const std::vector<Refusal>& problems = preparation.progress().problems;
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].commit == 0);
  CHECK(!problems[0].build);
  return problems[0].lines;
}

Error failed(const Session& session) {
  Preparation preparation(session);
  const Result<void> result = worked(preparation);
  REQUIRE(!result);
  return result.error();
}
}

TEST_CASE("a hook that refuses every title is heard for each commit, and nothing is written") {
  const Folder repo = own_change();
  hooked(repo.path(), "commit-msg", "echo no: $(head -n 1 \"$1\") >&2\nexit 7\n");
  Session session = opened(repo.path());
  const std::string head = head_of(repo.path());
  const Preparation preparation = prepared(session);
  const Progress& progress = preparation.progress();
  CHECK(progress.done == 5);
  CHECK(progress.all == 5);
  std::vector<std::string> heard{};
  for (const Refusal& refusal : progress.problems) {
    CHECK(refusal.commit == heard.size());
    REQUIRE(refusal.lines.size() == 1);
    CHECK(file_text(refusal.log) == refusal.lines[0] + "\n");
    CHECK(refusal.log.ends_with("/.git/pickygit/apply/logs/title-" +
                                std::to_string(refusal.commit + 1) + ".log"));
    heard.push_back(refusal.lines[0]);
  }
  CHECK(heard ==
        std::vector<std::string>{"no: Update golangci in test", "no: Update unused in .golangci",
                                 "no: Update flagErr in completions", "no: Add Fprintf to md_docs",
                                 "no: Update ShorthandDeprecated in yaml_docs"});
  const Result<std::string> result = apply(session, preparation);
  REQUIRE(!result);
  CHECK(result.error().exit == Exit::problems);
  CHECK(head_of(repo.path()) == head);
}

TEST_CASE("a hook that refuses one title stops the apply but not the other checks") {
  const Folder repo = own_change();
  hooked(repo.path(), "commit-msg",
         "echo x >> .git/ran\nif grep -q ' in completions$' \"$1\"; then exit 1; fi\n");
  const Preparation preparation = prepared(opened(repo.path()));
  REQUIRE(preparation.progress().problems.size() == 1);
  CHECK(preparation.progress().problems[0].commit == 2);
  CHECK(preparation.progress().problems[0].lines == std::vector<std::string>{"exit 1"});
  CHECK(file_text(repo.path() + "/.git/ran") == "x\nx\nx\nx\nx\n");
}

TEST_CASE("a hook that kills itself counts as it does for git commit") {
  const Folder repo = one_file();
  hooked(repo.path(), "commit-msg", "kill -9 $$\n");
  const Preparation preparation = prepared(opened(repo.path()));
  const Ran commit = run_git(repo.path(), {"commit", "-q", "--allow-empty", "-m", "one"});
  CHECK(preparation.progress().problems.empty() == (commit.status == 0));
}

TEST_CASE("a hook that rewrites the message has its text committed, cleaned as git cleans it") {
  const Folder repo = one_file();
  hooked(repo.path(), "commit-msg", "printf '\\n\\nRefs: 12  \\n\\n\\n' >> \"$1\"\n");
  Session session = opened(repo.path());
  took(session, Edit{Reword{.commit = 0, .title = "fix: more"}});
  applied(session);
  CHECK(run_git(repo.path(), {"cat-file", "commit", "HEAD"})
            .out.ends_with("\n\nfix: more\n\nRefs: 12\n"));
}

TEST_CASE("commits without an author or a committer are refused before the first title") {
  const std::vector<std::vector<Setting>> names{
      {}, {{"GIT_AUTHOR_NAME", "Author"}, {"GIT_AUTHOR_EMAIL", "author@example.com"}}};
  for (const std::vector<Setting>& name : names) {
    CAPTURE(name.size());
    const Folder repo = one_file();
    const Variables nobody({{"GIT_CONFIG_GLOBAL", repo.path() + "/none"}});
    const Variables author(name);
    said(repo.path(), {"config", "user.useConfigOnly", "true"});
    said(repo.path(), {"config", "--unset", "user.name"});
    said(repo.path(), {"config", "--unset", "user.email"});
    Preparation preparation(opened(repo.path()));
    CHECK(usage_error(worked(preparation)).starts_with("git var failed: fatal: "));
    CHECK(preparation.progress().done == 0);
  }
}

TEST_CASE("a hook reads the message as git commit gives it, with a line end") {
  const Folder repo = one_file();
  hooked(repo.path(), "commit-msg", "read -r title < \"$1\" && test \"$title\" = \"feat: one\"\n");
  Session session = opened(repo.path());
  took(session, Edit{Reword{.commit = 0, .title = "feat: one"}});
  applied(session);
  CHECK(said(repo.path(), {"log", "-1", "--format=%B"}) == "feat: one");
}

TEST_CASE("a message of one line is cleaned as well") {
  for (const std::string text :
       {"fix: more \\n", "fix: more\\n\\n", "fix: more\\t\\n", "fix: more\\r\\n", "fix: more"}) {
    CAPTURE(text);
    const Folder repo = one_file();
    hooked(repo.path(), "commit-msg", "printf '" + text + "' > \"$1\"\n");
    Session session = opened(repo.path());
    applied(session);
    CHECK(run_git(repo.path(), {"cat-file", "commit", "HEAD"}).out.ends_with("\n\nfix: more\n"));
  }
}

TEST_CASE("a title and body are committed as written, without spaces at the line ends") {
  const Folder repo = one_file();
  Session session = opened(repo.path());
  took(session, Edit{Reword{.commit = 0, .title = "fix: more ", .body = "# why  \n\n\n\nhow"}});
  applied(session);
  CHECK(run_git(repo.path(), {"cat-file", "commit", "HEAD"})
            .out.ends_with("\n\nfix: more\n\n# why\n\nhow\n"));
}

TEST_CASE("a hook that empties the message is a problem of its commit") {
  CHECK(lines_after(": > \"$1\"\n") == std::vector<std::string>{"the message is empty"});
  CHECK(lines_after("echo > \"$1\"\n") == std::vector<std::string>{"the message is empty"});
}

TEST_CASE("a hook that changes a file stops the apply, and its change stays") {
  const Folder repo = one_file();
  hooked(repo.path(), "commit-msg", "echo hook >> a.txt\n");
  const Error error = failed(opened(repo.path()));
  CHECK(error.exit == Exit::repo_changed);
  CHECK(error.message == "the repo changed since the plan; run pickygit again");
  CHECK(file_text(repo.path() + "/a.txt") == "a\nmore\nhook\n");
}

TEST_CASE("a hook that stages files does not change the person's index") {
  const Folder repo = one_file();
  hooked(repo.path(), "commit-msg", "git rm -q --cached a.txt\n");
  const std::string index = said(repo.path(), {"write-tree"});
  Session session = opened(repo.path());
  const Preparation preparation = prepared(session);
  CHECK(preparation.progress().problems.empty());
  CHECK(said(repo.path(), {"write-tree"}) == index);
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  CHECK(said(repo.path(), {"show", "HEAD:a.txt"}) == "a\nmore");
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("the last lines of a hook's output are shown without colours or bad bytes") {
  CHECK(lines_after("exit 3\n") == std::vector<std::string>{"exit 3"});
  CHECK(lines_after("printf '\\n  \\n'\nexit 3\n") == std::vector<std::string>{"exit 3"});
  CHECK(lines_after("for n in 1 2 3 4 5 6 7; do echo line $n; echo; done\nexit 1\n") ==
        std::vector<std::string>{"line 3", "line 4", "line 5", "line 6", "line 7"});
  CHECK(
      lines_after(
          "printf '\\033[(0123456789:;?xred\\033c\\tend\\n10%%\\r20%%\\r\\n\\377!\\a'\nexit 1\n") ==
      std::vector<std::string>{"red end", "10%", "20%", "\\xFF!"});
  CHECK(lines_after("printf 'x%0199d' 0\nexit 1\n") ==
        std::vector<std::string>{"x" + std::string(199, '0')});
  CHECK(lines_after("printf 'x%0199dyz' 0\nexit 1\n") ==
        std::vector<std::string>{"x" + std::string(199, '0')});
  CHECK(lines_after("printf 'x%0198d\\303\\251z' 0\nexit 1\n") ==
        std::vector<std::string>{"x" + std::string(198, '0')});
  CHECK(lines_after("printf 'first\\n%070000d\\nlast\\n' 0\nexit 1\n") ==
        std::vector<std::string>{std::string(200, '0'), "last"});
  CHECK(lines_after("printf 'AB\\n'; head -c 65534 /dev/zero | tr '\\0' '\\n'\nexit 1\n") ==
        std::vector<std::string>{"B"});
}

TEST_CASE("a hook that hangs never holds a turn up, and ends when the preparation is dropped") {
  const Folder repo = one_file();
  const std::string started = repo.path() + "/.git/started";
  hooked(repo.path(), "commit-msg",
         "echo x > \"$GIT_INDEX_FILE.lock\"\necho x > .git/started\nsleep 100\n");
  const Session session = opened(repo.path());
  {
    Preparation preparation(session);
    CHECK(soon([&] {
      CHECK(message_of(preparation.work()) == "(no error)");
      return path_exists(started);
    }));
    const auto began = std::chrono::steady_clock::now();
    CHECK(message_of(preparation.work()) == "(no error)");
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(1000));
    CHECK(preparation.progress().stage == Stage::titles);
    CHECK(preparation.progress().done == 0);
    const Error busy = failed(session);
    CHECK(busy.exit == Exit::usage);
    CHECK(busy.message ==
          "cannot write .git/pickygit/apply/lock: another pickygit is preparing to apply; wait for "
          "it");
  }
  remove_file(repo.path() + "/.git/hooks/commit-msg");
  CHECK(prepared(session).progress().problems.empty());
}

TEST_CASE("a preparation warns of what an apply would do that may not be meant") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  took(session,
       Edit{Move{.pieces = named(session.changes().files, {".golangci.yml:30"}), .to = left_out}});
  took(session, Edit{Reword{.commit = 0, .title = "fix: one"}});
  const Preparation loose = prepared(session);
  CHECK(loose.progress().warnings ==
        std::vector<std::string>{"HEAD is detached: the commits go on no branch",
                                 "draft titles left: 4", "files left out, whole or in part: 1",
                                 "no build check: git config pickygit.check \"<command>\""});
  CHECK(loose.progress().command.empty());
  CHECK(!loose.progress().signs);
}

TEST_CASE("nothing to warn of gives no warning but the missing build check") {
  const Folder repo = one_file();
  Session session = opened(repo.path());
  took(session, Edit{Reword{.commit = 0, .title = "fix: one"}});
  CHECK(prepared(session).progress().warnings ==
        std::vector<std::string>{"no build check: git config pickygit.check \"<command>\""});
}

TEST_CASE("a plan that has commits and a piece in none of them is not prepared") {
  const Folder repo = one_file();
  write_file(repo.path() + "/b.txt", "b\n");
  Session session = opened(repo.path());
  took(session, Edit{Move{.pieces = {Piece{.slot = 0}}, .to = unplaced}});
  CHECK_FALSE(session.saved().plan.commits.empty());
  CHECK(failed(session).exit == Exit::problems);
}

TEST_CASE("a plan with problems, without commits or of older files is not prepared") {
  const Folder repo = one_file();
  Session session = opened(repo.path());
  const Session before = session;
  took(session, Edit{Move{.pieces = {Piece{.slot = 0}}, .to = unplaced}});
  const Error unplaced_piece = failed(session);
  CHECK(unplaced_piece.exit == Exit::problems);
  CHECK(unplaced_piece.message == "the plan has problems or no commits");
  took(session, Edit{Move{.pieces = {Piece{.slot = 0}}, .to = left_out}});
  CHECK(failed(session).exit == Exit::problems);
  write_file(repo.path() + "/a.txt", "a\nother\n");
  CHECK(failed(before).exit == Exit::repo_changed);
  const Session later = opened(repo.path());
  said(repo.path(), {"commit", "-q", "--allow-empty", "-m", "other"});
  CHECK(failed(later).exit == Exit::repo_changed);
  CHECK(!path_exists(repo.path() + "/.git/pickygit/apply/COMMIT_EDITMSG"));
}
}
