#include <doctest/doctest.h>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "app/plan.hpp"
#include "app/planned.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/json/log_json.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "sessions.hpp"

namespace pickygit {
namespace {
std::string saved_file(const Folder& repo, const std::string& name) {
  return file_text(repo.path() + "/.git/pickygit/" + name);
}

SavedPlan start_of(const Session& session) {
  return SavedPlan{.base = session.history.now.base,
                   .tree = session.history.now.tree,
                   .version = 1,
                   .plan = plan(session.files)};
}

const Edit reword{Reword{.commit = 0, .title = "feat: one"}};
const Edit note{SetNote{.commit = 0, .note = "why"}};
}

TEST_CASE("line 1 of ops.jsonl is the start plan, plan.json is the same, git status is unchanged") {
  const Folder repo = real_change("cobra", 3);
  const std::string status = run_git(repo.path(), {"status", "--porcelain"}).out;
  const Session session = opened(repo.path());
  CHECK(session.history.now == start_of(session));
  CHECK(saved_file(repo, "ops.jsonl") == write_plan_json(session.files, start_of(session)));
  CHECK(saved_file(repo, "plan.json") == saved_file(repo, "ops.jsonl"));
  CHECK(names_in(repo.path() + "/.git/pickygit") ==
        std::vector<std::string>{"files.index", "files.index.log", "ops.jsonl", "plan.json"});
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == status);
  CHECK(planned_in(repo.path()).plan == session.history.now.plan);
}

TEST_CASE("each edit appends its line and rewrites plan.json; the next pickygit replays the log") {
  const Folder repo = real_change("cobra", 2);
  Session session = opened(repo.path());
  std::string log = saved_file(repo, "ops.jsonl");
  for (const Step& step : {Step{Edit{Move{.pieces = {Piece{.slot = 0}}, .to = unplaced}}},
                           Step{reword}, Step{Undo{}}}) {
    log += log_line(session.files, session.history.now.version, step);
    took(session, step);
    CHECK(saved_file(repo, "ops.jsonl") == log);
    CHECK(saved_file(repo, "plan.json") == write_plan_json(session.files, session.history.now));
  }
  CHECK(session.history.now.version == 4);
  Session again = opened(repo.path());
  CHECK(again.history.now == session.history.now);
  took(again, Redo{});
  CHECK(again.history.now.plan.commits[0].title == "feat: one");
  const std::string redone = saved_file(repo, "ops.jsonl");
  took(again, reword);
  CHECK(saved_file(repo, "ops.jsonl") == redone);
  CHECK(again.history.now.version == 5);
}

TEST_CASE("a torn last line is cut before the next edit is written") {
  const Folder repo = real_change("cobra", 3);
  Session session = opened(repo.path());
  took(session, reword);
  const std::string kept = saved_file(repo, "ops.jsonl");
  const std::string log = repo.path() + "/.git/pickygit/ops.jsonl";
  write_file(log, kept + R"({"who":"user","before":2,"af)");
  set_read_only(log, true);
  const std::string refused = usage_error(open_session(repo.path()));
  set_read_only(log, false);
  CHECK(refused.starts_with("cannot write .git/pickygit/ops.jsonl: "));
  CHECK(refused.size() > std::string("cannot write .git/pickygit/ops.jsonl: ").size());
  Session again = opened(repo.path());
  CHECK(saved_file(repo, "ops.jsonl") == kept);
  CHECK(again.history.now == session.history.now);
  took(again, note);
  CHECK(saved_file(repo, "ops.jsonl") == kept + log_line(again.files, 2, note));
}

TEST_CASE("a bad line before the last keeps the edits before it and drops the rest") {
  const Folder repo = real_change("cobra", 3);
  Session session = opened(repo.path());
  took(session, reword);
  const SavedPlan first = session.history.now;
  const std::string kept = saved_file(repo, "ops.jsonl");
  took(session, note);
  const std::string rest = saved_file(repo, "ops.jsonl").substr(kept.size());
  write_file(repo.path() + "/.git/pickygit/ops.jsonl", kept + "{\n" + rest);
  const Session again = opened(repo.path());
  CHECK(again.history.now == first);
  CHECK(saved_file(repo, "ops.jsonl") == kept);
}

TEST_CASE("an edit made after another pickygit changed the log is dropped, and the log loaded") {
  const Folder repo = real_change("cobra", 3);
  Session one = opened(repo.path());
  Session two = opened(repo.path());
  took(one, reword);
  CHECK(usage_error(take(two, note)) == "the plan changed in another pickygit; press again");
  CHECK(two.history.now == one.history.now);
  took(two, note);
  CHECK(saved_file(repo, "ops.jsonl") == write_plan_json(one.files, start_of(one)) +
                                             log_line(one.files, 1, reword) +
                                             log_line(one.files, 2, note));
}

TEST_CASE("a lock held for 2 s stops the edit; one let go sooner does not") {
  const Folder repo = real_change("cobra", 3);
  Session session = opened(repo.path());
  const std::string lock = repo.path() + "/.git/pickygit/plan.lock";
  write_file(lock + "/keep", "");
  const std::string log = saved_file(repo, "ops.jsonl");
  const auto began = std::chrono::steady_clock::now();
  CHECK(usage_error(take(session, reword)) ==
        "cannot write .git/pickygit/plan.lock: another pickygit is writing; delete it if none is");
  const auto waited = std::chrono::steady_clock::now() - began;
  CHECK(waited >= std::chrono::milliseconds(1990));
  CHECK(waited < std::chrono::milliseconds(2900));
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.history.now.version == 1);
  remove_file(lock + "/keep");
  std::thread other([&lock] {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    remove_file(lock);
  });
  const Result<void> taken = take(session, reword);
  other.join();
  CHECK((taken ? std::string() : taken.error().message) == "");
  CHECK(session.history.now.version == 2);
  CHECK_FALSE(path_exists(lock));
}

TEST_CASE("a lock that can't be made gives the system's reason" * doctest::test_suite("heavy")) {
  if (!posix()) {
    return;
  }
  const Folder repo = real_change("cobra", 3);
  Session session = opened(repo.path());
  set_read_only(repo.path() + "/.git/pickygit", true);
  const std::string refused = usage_error(take(session, reword));
  set_read_only(repo.path() + "/.git/pickygit", false);
  const std::string prefix = "cannot write .git/pickygit/plan.lock: ";
  CHECK(refused.starts_with(prefix));
  CHECK(refused != prefix + "another pickygit is writing; delete it if none is");
  CHECK(session.history.now.version == 1);
}

TEST_CASE("a disk error leaves the plan and the log as they were") {
  const Folder repo = real_change("cobra", 3);
  Session session = opened(repo.path());
  const std::string folder = repo.path() + "/.git/pickygit/";
  const std::string log = saved_file(repo, "ops.jsonl");
  write_file(folder + "plan.json.tmp/keep", "");
  CHECK(usage_error(take(session, reword)).starts_with("cannot write .git/pickygit/plan.json: "));
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.history.now == start_of(session));
  remove_file(folder + "plan.json.tmp/keep");
  remove_file(folder + "plan.json.tmp");
  set_read_only(folder + "ops.jsonl", true);
  const std::string refused = usage_error(take(session, reword));
  set_read_only(folder + "ops.jsonl", false);
  CHECK(refused.starts_with("cannot write .git/pickygit/ops.jsonl: "));
  CHECK(refused.size() > std::string("cannot write .git/pickygit/ops.jsonl: ").size());
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.history.now == start_of(session));
  took(session, reword);
  CHECK(saved_file(repo, "ops.jsonl") == log + log_line(session.files, 1, reword));
  CHECK(opened(repo.path()).history.now == session.history.now);
}

TEST_CASE("a log or plan file that can't be written gives the path and the system's reason") {
  const Folder repo = real_change("cobra", 3);
  const std::string folder = repo.path() + "/.git/pickygit/";
  for (const std::string name : {"ops.jsonl", "ops.jsonl.tmp", "plan.json", "plan.json.tmp"}) {
    CAPTURE(name);
    write_file(folder + name + "/keep", "x");
    const std::string message = usage_error(plan_uncommitted(repo.path()));
    const std::string prefix =
        "cannot write .git/pickygit/" + name.substr(0, name.find(".tmp")) + ": ";
    CHECK(message.starts_with(prefix));
    CHECK(message.size() > prefix.size());
    const bool logged = name.starts_with("plan");
    std::vector<std::string> names{"files.index", "files.index.log", name};
    if (logged) {
      names.insert(names.begin() + 2, "ops.jsonl");
    }
    CHECK(names_in(folder) == names);
    remove_file(folder + name + "/keep");
    remove_file(folder + name);
    if (logged) {
      remove_file(folder + "ops.jsonl");
    }
  }
}

TEST_CASE("from a subfolder, the message names the git dir as git prints it there") {
  const Folder repo = real_change("cobra", 3);
  write_file(repo.path() + "/.git/pickygit/plan.json/keep", "x");
  const std::string folder = repo.path() + "/doc";
  const std::string git_dir = run_git(folder, {"rev-parse", "--git-dir"}).out;
  REQUIRE(git_dir.ends_with("/.git\n"));
  REQUIRE(git_dir != ".git\n");
  const std::string prefix =
      "cannot write " + git_dir.substr(0, git_dir.size() - 1) + "/pickygit/plan.json: ";
  const std::string message = usage_error(plan_uncommitted(folder));
  CHECK(message.starts_with(prefix));
  CHECK(message.size() > prefix.size());
}

TEST_CASE("when git no longer has the old tree, or the base moved, the plan starts again") {
  const Folder repo = real_change("cobra", 3);
  write_file(repo.path() + "/doc/new.md", "one\n");
  Session session = opened(repo.path());
  took(session, reword);
  write_file(repo.path() + "/doc/new.md", "two\n");
  CHECK(run_git(repo.path(), {"prune", "--expire=now"}).status == 0);
  const Session pruned = opened(repo.path());
  CHECK(pruned.history.now == start_of(pruned));
  CHECK(saved_file(repo, "ops.jsonl") == write_plan_json(pruned.files, start_of(pruned)));
  Session carried_over = opened(repo.path());
  took(carried_over, reword);
  CHECK(run_git(repo.path(), {"-c", "user.name=pickygit", "-c", "user.email=pickygit@example.com",
                              "commit", "-q", "--allow-empty", "-m", "empty"})
            .status == 0);
  const Session moved = opened(repo.path());
  CHECK(moved.history.now == start_of(moved));
  CHECK(moved.history.now.base != session.history.now.base);
}
}
