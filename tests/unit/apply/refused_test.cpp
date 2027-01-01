#include <doctest/doctest.h>

#include <chrono>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "check/shell.hpp"
#include "core/apply/record.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "fixture.hpp"
#include "git/change/change_in.hpp"
#include "git/write/written.hpp"
#include "prepared.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
const std::string changed = "the repo changed since the plan; run pickygit again";
const std::vector<std::string> backups{"for-each-ref", "--format=%(refname)", "refs/pickygit/"};

std::string index_lock(const Folder& repo) { return repo.path() + "/.git/index.lock"; }

std::thread letting_go(const Folder& repo, std::chrono::milliseconds after) {
  return std::thread([lock = index_lock(repo), after] {
    std::this_thread::sleep_for(after);
    remove_file(lock);
  });
}

struct Meanwhile {
  std::function<void(const std::string&)> change{};
  Exit exit{};
  std::string message{};
};

std::function<void(const std::string&)> git_does(const std::vector<std::string>& args) {
  return [args](const std::string& folder) { said(folder, args); };
}
}

TEST_CASE("an apply writes nothing when the files, the branch or the plan changed meanwhile") {
  const std::vector<Meanwhile> table{
      {[](const std::string& folder) { write_file(folder + "/new.txt", "x\n"); },
       Exit::repo_changed, changed},
      {git_does({"commit", "-q", "--allow-empty", "-m", "other"}), Exit::repo_changed, changed},
      {git_does({"checkout", "-q", "-b", "other"}), Exit::repo_changed, changed},
      {[](const std::string& folder) {
         Session other = opened(folder);
         took(other, Edit{SetNote{.commit = 0, .note = "why"}});
       },
       Exit::repo_changed, "the plan changed in another pickygit"},
      {[](const std::string& folder) {
         write_file(folder + "/.git/MERGE_HEAD", head_of(folder) + "\n");
       },
       Exit::usage, "a merge is in progress"}};
  for (const Meanwhile& meanwhile : table) {
    CAPTURE(meanwhile.message);
    const Folder repo = own_change();
    said(repo.path(), {"checkout", "-q", "-B", "topic"});
    said(repo.path(), {"add", "command_test.go"});
    Session session = opened(repo.path());
    const Preparation preparation = prepared(session);
    meanwhile.change(repo.path());
    const std::string head = head_of(repo.path());
    const std::string index = said(repo.path(), {"write-tree"});
    const Result<std::string> result = apply(session, preparation);
    REQUIRE(!result);
    CHECK(result.error().exit == meanwhile.exit);
    CHECK(result.error().message.starts_with(meanwhile.message));
    CHECK(head_of(repo.path()) == head);
    CHECK(said(repo.path(), {"write-tree"}) == index);
    CHECK(said(repo.path(), backups).empty());
  }
}

TEST_CASE("a plan made on no branch is not written once one is checked out") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  const Preparation preparation = prepared(session);
  const std::string head = head_of(repo.path());
  said(repo.path(), {"switch", "-q", "-c", "fix"});
  const Result<std::string> result = apply(session, preparation);
  REQUIRE(!result);
  CHECK(result.error().exit == Exit::repo_changed);
  CHECK(head_of(repo.path()) == head);
}

TEST_CASE("a plan edited or a branch switched while an apply prepares is not ready") {
  const std::vector<Meanwhile> table{
      {[](const std::string& folder) {
         Session other = opened(folder);
         took(other, Edit{SetNote{.commit = 0, .note = "why"}});
       },
       Exit::repo_changed, "the plan changed in another pickygit"},
      {git_does({"switch", "-q", "-c", "other"}), Exit::repo_changed, changed}};
  for (const Meanwhile& meanwhile : table) {
    CAPTURE(meanwhile.message);
    const Folder repo = own_change();
    said(repo.path(), {"checkout", "-q", "-B", "topic"});
    Preparation preparation(opened(repo.path()));
    REQUIRE(soon([&] {
      CHECK(message_of(preparation.work()) == "(no error)");
      return preparation.progress().done > 0;
    }));
    meanwhile.change(repo.path());
    const Result<void> result = worked(preparation);
    REQUIRE(!result);
    CHECK(result.error().exit == meanwhile.exit);
    CHECK(result.error().message == meanwhile.message);
    CHECK(preparation.progress().stage != Stage::ready);
  }
}

TEST_CASE("after a refused apply the session holds the plan as it is now") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  {
    const Preparation preparation = prepared(session);
    write_file(repo.path() + "/new.txt", "x\n");
    CHECK(message_of(apply(session, preparation)) == changed);
  }
  CHECK(session.changes().files.size() == 10);
  CHECK(session.saved() == opened(repo.path()).saved());
  applied(session);
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("an apply waits for another pickygit that writes, then gives up and changes nothing") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  const Preparation preparation = prepared(session);
  const std::string head = head_of(repo.path());
  const int held = hold(repo.path() + "/.git/pickygit/plan.lock");
  CHECK(usage_error(apply(session, preparation)) ==
        "cannot write .git/pickygit/plan.lock: another pickygit is writing; try again when it's "
        "done");
  CHECK(let_go(held));
  CHECK(head_of(repo.path()) == head);
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("an apply waits while another program holds git's index") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  const Preparation preparation = prepared(session);
  write_file(index_lock(repo), "");
  std::thread other = letting_go(repo, std::chrono::milliseconds(1000));
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  other.join();
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("an index held too long is finished by the next start, and the apply says so") {
  const Folder repo = own_change();
  const std::string tree = change_in(repo.path()).tree;
  Session session = opened(repo.path());
  const Preparation preparation = prepared(session);
  hooked(repo.path(), "reference-transaction",
         "[ \"$1\" != committed ] || echo > .git/index.lock\n");
  const std::string told = usage_error(apply(session, preparation));
  CHECK(told.starts_with("the commits are written; start pickygit again to finish: git "));
  CHECK(told.contains("index.lock"));
  CHECK(said(repo.path(), {"rev-parse", "HEAD^{tree}"}) == tree);
  std::thread other = letting_go(repo, std::chrono::milliseconds(300));
  const Session next = opened(repo.path());
  other.join();
  CHECK(!next.notice().empty());
  CHECK(next.changes().files.empty());
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("neither a preparation nor an apply waits for a program that a hook leaves running") {
  if (!posix()) {
    return;
  }
  for (const std::string left : {"sleep 40 &\n", "sleep 40 </dev/null >/dev/null 2>&1 &\n"}) {
    CAPTURE(left);
    const Folder repo = own_change();
    Session session = opened(repo.path());
    hooked(repo.path(), "reference-transaction", left);
    hooked(repo.path(), "post-index-change", left);
    const auto began = std::chrono::steady_clock::now();
    CHECK(message_of(apply(session, prepared(session))) == "(no error)");
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(20));
  }
}

TEST_CASE("a hook may warn on its error output without stopping the apply") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  for (const std::string hook : {"reference-transaction", "post-index-change"}) {
    hooked(repo.path(), hook, "set -e\necho careful >&2\necho " + hook + " >> .git/heard\n");
  }
  CHECK(message_of(apply(session, prepared(session))) == "(no error)");
  CHECK(status_of(repo.path()).empty());
  const std::string heard = file_text(repo.path() + "/.git/heard");
  CHECK(heard.contains("reference-transaction"));
  CHECK(heard.contains("post-index-change"));
}

TEST_CASE("a hook that refuses the move leaves the branch, the index and no record") {
  const Folder repo = own_change();
  said(repo.path(), {"add", "command_test.go"});
  Session session = opened(repo.path());
  const Preparation preparation = prepared(session);
  const std::string head = head_of(repo.path());
  const std::string index = said(repo.path(), {"write-tree"});
  hooked(repo.path(), "reference-transaction", "exit 1\n");
  CHECK(usage_error(apply(session, preparation)).starts_with("git update-ref failed: "));
  remove_file(repo.path() + "/.git/hooks/reference-transaction");
  CHECK(head_of(repo.path()) == head);
  CHECK(said(repo.path(), {"write-tree"}) == index);
  CHECK(!last_applied(file_text(repo.path() + "/.git/pickygit/ops.jsonl")));
  CHECK(session.notice().empty());
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("commits that are not ready are not written") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  const std::string head = head_of(repo.path());
  const Result<std::string> result = apply(session, Preparation(session));
  REQUIRE(!result);
  CHECK(result.error().exit == Exit::problems);
  CHECK(result.error().message == "the commits are not ready to be written");
  CHECK(head_of(repo.path()) == head);
}
}
