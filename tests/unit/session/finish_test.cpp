#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "app/finish.hpp"
#include "app/folder.hpp"
#include "app/session.hpp"
#include "core/apply/record.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change/change_in.hpp"
#include "git/write/written.hpp"
#include "sessions.hpp"

namespace pickygit {
namespace {
const std::string finished = "finished an apply that was broken off; your files are untouched";

std::string log_of(const Folder& repo) { return repo.path() + "/.git/pickygit/ops.jsonl"; }

std::string staged(const Folder& repo) { return said(repo.path(), {"write-tree"}); }

Applied recorded(const Folder& repo) {
  const std::string tree = change_in(repo.path()).tree;
  const Applied applied{.tip = said(repo.path(), {"commit-tree", "-p", "HEAD", "-m", "all", tree}),
                        .index = staged(repo)};
  write_file(log_of(repo), file_text(log_of(repo)) + applied_line(applied));
  return applied;
}

void moved_to(const Folder& repo, const std::string& tip) {
  said(repo.path(), {"update-ref", "--no-deref", "HEAD", tip});
}
}

TEST_CASE(
    "an apply broken off after its branch moved is finished by the next start, which says so") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  said(repo.path(), {"add", "command_test.go"});
  CHECK(opened(repo.path()).notice().empty());
  const std::string tree = change_in(repo.path()).tree;
  moved_to(repo, recorded(repo).tip);
  CHECK(!said(repo.path(), {"status", "--porcelain"}).empty());
  const Session session = opened(repo.path());
  CHECK(session.notice() == finished);
  CHECK(session.changes().files.empty());
  CHECK(said(repo.path(), {"status", "--porcelain"}).empty());
  CHECK(change_in(repo.path()).tree == tree);
  CHECK(!last_applied(file_text(log_of(repo))));
  CHECK(opened(repo.path()).notice().empty());
}

TEST_CASE("an apply broken off before its branch moved leaves the index, the plan and no notice") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  said(repo.path(), {"add", "command_test.go"});
  Session before = opened(repo.path());
  took(before, Edit{Reword{.commit = 0, .title = "feat: one"}});
  const std::string log = file_text(log_of(repo));
  const std::string index = staged(repo);
  const std::string head = said(repo.path(), {"rev-parse", "HEAD"});
  recorded(repo);
  CHECK(!finish_apply(before.repo(), saved_folder(before.repo())).value_or(true));
  CHECK(file_text(log_of(repo)) == log);
  recorded(repo);
  const Session session = opened(repo.path());
  CHECK(session.notice().empty());
  CHECK(session.saved() == before.saved());
  CHECK(file_text(log_of(repo)) == log);
  CHECK(staged(repo) == index);
  CHECK(said(repo.path(), {"rev-parse", "HEAD"}) == head);
}

TEST_CASE("a record cut off while it was written counts for nothing") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  said(repo.path(), {"add", "command_test.go"});
  const Session before = opened(repo.path());
  const std::string log = file_text(log_of(repo));
  const std::string index = staged(repo);
  const Applied applied = recorded(repo);
  const std::string whole = file_text(log_of(repo));
  for (const std::size_t cut : std::vector<std::size_t>{1, 5, whole.size() - log.size() - 1}) {
    CAPTURE(cut);
    write_file(log_of(repo), whole.substr(0, whole.size() - cut));
    const Session session = opened(repo.path());
    CHECK(session.notice().empty());
    CHECK(session.saved() == before.saved());
    CHECK(staged(repo) == index);
  }
  CHECK(file_text(log_of(repo)) == log);
  CHECK(said(repo.path(), {"rev-parse", "HEAD"}) != applied.tip);
}

TEST_CASE("an index that already equals the new branch was not broken off") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  said(repo.path(), {"add", "-A"});
  CHECK(opened(repo.path()).notice().empty());
  moved_to(repo, recorded(repo).tip);
  CHECK(opened(repo.path()).notice().empty());
  CHECK(!last_applied(file_text(log_of(repo))));
  CHECK(said(repo.path(), {"status", "--porcelain"}).empty());
}

TEST_CASE("what was staged or committed after an apply broke off stays as it is") {
  const std::vector<std::vector<std::vector<std::string>>> later{
      {{"rm", "-q", "-f", "--cached", "completions.go"}},
      {{"commit", "-q", "--allow-empty", "-m", "later"}}};
  for (const std::vector<std::vector<std::string>>& commands : later) {
    const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
    said(repo.path(), {"add", "command_test.go"});
    CHECK(opened(repo.path()).notice().empty());
    moved_to(repo, recorded(repo).tip);
    for (const std::vector<std::string>& command : commands) {
      said(repo.path(), command);
    }
    const std::string index = staged(repo);
    CHECK(opened(repo.path()).notice().empty());
    CHECK(staged(repo) == index);
    CHECK(!last_applied(file_text(log_of(repo))));
  }
}

TEST_CASE("a finish that fails is an error, keeps the record, and the next start tries again") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(opened(repo.path()).notice().empty());
  const Applied applied = recorded(repo);
  moved_to(repo, applied.tip);
  const std::string lock = repo.path() + "/.git/index.lock";
  write_file(lock, "");
  CHECK(usage_error(Session::open(repo.path())).starts_with("git "));
  CHECK(last_applied(file_text(log_of(repo))) == applied);
  remove_file(lock);
  CHECK(opened(repo.path()).notice() == finished);
}

TEST_CASE("a record in a log whose first line is damaged finishes nothing") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo at = opened(repo.path()).repo();
  const Applied applied = recorded(repo);
  const std::string index = staged(repo);
  moved_to(repo, applied.tip);
  write_file(log_of(repo), "{\n" + applied_line(applied));
  CHECK(finish_apply(at, saved_folder(at)) == false);
  CHECK(staged(repo) == index);
}

TEST_CASE("a record in a repo without a commit is dropped") {
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a", "x\n");
  CHECK(opened(repo.path()).notice().empty());
  const std::string log = file_text(log_of(repo));
  write_file(log_of(repo),
             log + applied_line({.tip = std::string(40, '1'), .index = staged(repo)}));
  CHECK(opened(repo.path()).notice().empty());
  CHECK(file_text(log_of(repo)) == log);
}
}
