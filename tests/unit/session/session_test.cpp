#include <doctest/doctest.h>

#include <chrono>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "app/planned.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
#include "sessions.hpp"

namespace pickygit {
namespace {
std::string saved_file(const Folder& repo, const std::string& name) {
  return file_text(repo.path() + "/.git/pickygit/" + name);
}

SavedPlan start_of(const Session& session) {
  const Result<Repo> repo =
      find_git(session.folder).and_then([](const Git& git) { return find_repo(git); });
  REQUIRE(repo);
  const Result<std::vector<std::string>> sample =
      read_sample(*repo, Uncommitted{.base = session.history.now.base});
  REQUIRE(sample);
  return SavedPlan{.base = session.history.now.base,
                   .tree = session.history.now.tree,
                   .version = 1,
                   .plan = plan(session.files, *sample)};
}

std::string system_reason(std::errc posix_code, int windows_code) {
  return std::error_code(posix() ? static_cast<int>(posix_code) : windows_code,
                         std::system_category())
      .message();
}

constexpr int access_denied = 5;
const std::string denied = std::make_error_code(std::errc::permission_denied).message();
const std::string not_empty = system_reason(std::errc::directory_not_empty, 145);
const std::string is_folder = system_reason(std::errc::is_a_directory, access_denied);
const Edit reword{Reword{.commit = 0, .title = "feat: one"}};
const Edit note{SetNote{.commit = 0, .note = "why"}};
}

TEST_CASE("line 1 of ops.jsonl is the start plan, plan.json is the same, git status is unchanged") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  const std::string status = run_git(repo.path(), {"status", "--porcelain"}).out;
  const Session session = opened(repo.path());
  CHECK(session.history.now == start_of(session));
  CHECK(saved_file(repo, "ops.jsonl") == write_plan_json(session.files, start_of(session)));
  const std::string bytes = saved_file(repo, "plan.json");
  CHECK(bytes == saved_file(repo, "ops.jsonl"));
  CHECK(bytes.ends_with('\n'));
  CHECK(bytes.find('\n') == bytes.size() - 1);
  CHECK(bytes.find('\r') == std::string::npos);
  CHECK(names_in(repo.path() + "/.git/pickygit") ==
        std::vector<std::string>{"files.index", "files.index.log", "ops.jsonl", "plan.json"});
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == status);
  CHECK(planned_in(repo.path()).plan == session.history.now.plan);
}

TEST_CASE("each edit appends its line and rewrites plan.json; the next pickygit replays the log") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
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
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string kept = saved_file(repo, "ops.jsonl");
  const std::string log = repo.path() + "/.git/pickygit/ops.jsonl";
  write_file(log, kept + R"({"who":"user","before":2,"af)");
  set_read_only(log, true);
  const std::string refused = usage_error(open_session(repo.path()));
  set_read_only(log, false);
  CHECK(refused == "cannot write .git/pickygit/ops.jsonl: " +
                       system_reason(std::errc::permission_denied, access_denied));
  Session again = opened(repo.path());
  CHECK(saved_file(repo, "ops.jsonl") == kept);
  CHECK(again.history.now == session.history.now);
  set_read_only(log, true);
  const Result<Session> whole = open_session(repo.path());
  set_read_only(log, false);
  CHECK((whole ? std::string() : whole.error().message) == "");
  CHECK((whole && whole->history.now == again.history.now));
  took(again, note);
  CHECK(saved_file(repo, "ops.jsonl") == kept + log_line(again.files, 2, note));
}

TEST_CASE("a bad line before the last keeps the edits before it and drops the rest") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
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
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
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
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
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

TEST_CASE("a lock that can't be made gives the system's reason" * doctest::test_suite("heavy") *
          doctest::skip(!posix())) {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  set_read_only(repo.path() + "/.git/pickygit", true);
  const std::string refused = usage_error(take(session, reword));
  set_read_only(repo.path() + "/.git/pickygit", false);
  CHECK(refused == "cannot write .git/pickygit/plan.lock: " + denied);
  CHECK(session.history.now.version == 1);
}

TEST_CASE("a lock that can't be deleted gives the system's reason" * doctest::skip(!posix())) {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  const Session session = opened(repo.path());
  const std::string folder = repo.path() + "/.git/pickygit";
  const Folder fake = temp_folder();
  const std::string program = git_in(repo.path()).program;
  make_script(fake.path() + "/git", "#!/bin/sh\ncase \" $* \" in *\" log \"*) /bin/chmod a-w '" +
                                        folder + "' ;; esac\nexec '" + program + "' \"$@\"\n");
  std::string refused;
  {
    const Variables path(
        {{"PATH", joined({fake.path(), program.substr(0, program.find_last_of('/'))})}});
    refused = usage_error(open_session(repo.path()));
  }
  set_read_only(folder, false);
  CHECK(refused == "cannot delete .git/pickygit/plan.lock: " + denied);
  remove_file(folder + "/plan.lock");
  CHECK(opened(repo.path()).history.now == session.history.now);
}

TEST_CASE("a disk error leaves the plan and the log as they were") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  const std::string folder = repo.path() + "/.git/pickygit/";
  const std::string log = saved_file(repo, "ops.jsonl");
  write_file(folder + "plan.json.tmp/keep", "");
  CHECK(usage_error(take(session, reword)) == "cannot write .git/pickygit/plan.json: " + not_empty);
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.history.now == start_of(session));
  remove_file(folder + "plan.json.tmp/keep");
  remove_file(folder + "plan.json.tmp");
  set_read_only(folder + "ops.jsonl", true);
  const std::string refused = usage_error(take(session, reword));
  set_read_only(folder + "ops.jsonl", false);
  CHECK(refused == "cannot write .git/pickygit/ops.jsonl: " + denied);
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.history.now == start_of(session));
  took(session, reword);
  CHECK(saved_file(repo, "ops.jsonl") == log + log_line(session.files, 1, reword));
  CHECK(opened(repo.path()).history.now == session.history.now);
}

TEST_CASE("a log or plan file that can't be written gives the path and the system's reason") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  const std::string folder = repo.path() + "/.git/pickygit/";
  const std::string folder_read =
      posix() ? std::make_error_code(std::errc::is_a_directory).message() : denied;
  const std::vector<std::pair<std::string, std::string>> messages{
      {"ops.jsonl", "cannot read .git/pickygit/ops.jsonl: " + folder_read},
      {"ops.jsonl.tmp", "cannot write .git/pickygit/ops.jsonl: " + not_empty},
      {"plan.json", "cannot write .git/pickygit/plan.json: " + is_folder},
      {"plan.json.tmp", "cannot write .git/pickygit/plan.json: " + not_empty}};
  for (const auto& [name, message] : messages) {
    CAPTURE(name);
    write_file(folder + name + "/keep", "x");
    CHECK(usage_error(plan_uncommitted(repo.path())) == message);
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
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  write_file(repo.path() + "/.git/pickygit/plan.json/keep", "x");
  const std::string folder = repo.path() + "/doc";
  const std::string git_dir = run_git(folder, {"rev-parse", "--git-dir"}).out;
  REQUIRE(git_dir.ends_with("/.git\n"));
  REQUIRE(git_dir != ".git\n");
  CHECK(usage_error(plan_uncommitted(folder)) == "cannot write " +
                                                     git_dir.substr(0, git_dir.size() - 1) +
                                                     "/pickygit/plan.json: " + is_folder);
}

TEST_CASE(
    "when git no longer has the old tree, its start doesn't fit, or the base moved, the plan "
    "starts again") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  write_file(repo.path() + "/doc/new.md", "one\n");
  Session session = opened(repo.path());
  took(session, reword);
  write_file(repo.path() + "/doc/new.md", "two\n");
  CHECK(run_git(repo.path(), {"prune", "--expire=now"}).status == 0);
  const Session pruned = opened(repo.path());
  CHECK(pruned.history.now == start_of(pruned));
  CHECK(saved_file(repo, "ops.jsonl") == write_plan_json(pruned.files, start_of(pruned)));
  Session edited = opened(repo.path());
  took(edited, reword);
  std::string log = saved_file(repo, "ops.jsonl");
  const std::string id = "\"doc/new.md:0\"";
  REQUIRE(log.find(id) < log.find('\n'));
  log.replace(log.find(id), id.size(), "\"doc/gone.md:0\"");
  write_file(repo.path() + "/.git/pickygit/ops.jsonl", log);
  write_file(repo.path() + "/doc/new.md", "three\n");
  const Session misfit = opened(repo.path());
  CHECK(misfit.history.now == start_of(misfit));
  CHECK(saved_file(repo, "ops.jsonl") == write_plan_json(misfit.files, start_of(misfit)));
  Session carried_over = opened(repo.path());
  took(carried_over, reword);
  CHECK(run_git(repo.path(), {"-c", "user.name=pickygit", "-c", "user.email=pickygit@example.com",
                              "commit", "-q", "--allow-empty", "-m", "empty"})
            .status == 0);
  const Session moved = opened(repo.path());
  CHECK(moved.history.now == start_of(moved));
  CHECK(moved.history.now.base != session.history.now.base);
}

TEST_CASE("a pickygit waiting for the lock reads nothing, and two opened at once lose nothing") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string folder = repo.path() + "/.git/pickygit/";
  const std::string log = saved_file(repo, "ops.jsonl");
  remove_file(folder + "files.index");
  write_file(folder + "plan.lock/keep", "");
  std::vector<Result<Session>> both(2);
  std::vector<std::thread> threads;
  for (Result<Session>& each : both) {
    threads.emplace_back([&each, &repo] { each = open_session(repo.path()); });
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  CHECK_FALSE(path_exists(folder + "files.index"));
  remove_file(folder + "plan.lock/keep");
  remove_file(folder + "plan.lock");
  for (std::thread& each : threads) {
    each.join();
  }
  for (const Result<Session>& each : both) {
    CHECK((each ? each->history.now == session.history.now
                : usage_error(each) == "cannot write .git/pickygit/plan.lock: another pickygit "
                                       "is writing; delete it if none is"));
  }
  CHECK(saved_file(repo, "ops.jsonl") == log);
}

TEST_CASE("a log that can't be read stops with the reason and replaces nothing" *
          doctest::skip(!posix())) {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string log = repo.path() + "/.git/pickygit/ops.jsonl";
  const std::string kept = saved_file(repo, "ops.jsonl");
  set_write_only(log, true);
  const std::string refused = usage_error(open_session(repo.path()));
  const std::string taken = usage_error(take(session, note));
  set_write_only(log, false);
  CHECK(refused == "cannot read .git/pickygit/ops.jsonl: " + denied);
  CHECK(taken == refused);
  CHECK(saved_file(repo, "ops.jsonl") == kept);
  CHECK(opened(repo.path()).history.now == session.history.now);
}

TEST_CASE("plan.json left behind the log is written on the next open, and one in step is left") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string folder = repo.path() + "/.git/pickygit/";
  write_file(repo.path() + "/doc/new.md", "one\n");
  write_file(folder + "plan.json.tmp/keep", "");
  CHECK(usage_error(open_session(repo.path())) ==
        "cannot write .git/pickygit/plan.json: " + not_empty);
  remove_file(folder + "plan.json.tmp/keep");
  remove_file(folder + "plan.json.tmp");
  const Session carried_over = opened(repo.path());
  CHECK(carried_over.history.now.version == 3);
  CHECK(saved_file(repo, "plan.json") ==
        write_plan_json(carried_over.files, carried_over.history.now));
  write_file(folder + "ops.jsonl",
             saved_file(repo, "ops.jsonl") + log_line(carried_over.files, 3, note));
  const Session appended = opened(repo.path());
  CHECK(appended.history.now.plan.commits[0].note == "why");
  CHECK(saved_file(repo, "plan.json") == write_plan_json(appended.files, appended.history.now));
  write_file(folder + "plan.json.tmp/keep", "");
  CHECK(opened(repo.path()).history.now == appended.history.now);
}

TEST_CASE("a plan nobody changed is planned again when the files change, not carried over") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  opened(repo.path());
  write_file(repo.path() + "/doc/new.md", "one\n");
  const Session again = opened(repo.path());
  CHECK(again.history.now == start_of(again));
  CHECK(saved_file(repo, "ops.jsonl") == write_plan_json(again.files, start_of(again)));
}

TEST_CASE(
    "with no change plan.json is empty and the log is kept, so stash, run and pop keep the plan") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string log = saved_file(repo, "ops.jsonl");
  const std::string snapshot = saved_file(repo, "plan.json");
  REQUIRE(run_git(repo.path(), {"stash", "-q", "-u"}).status == 0);
  const Session empty = opened(repo.path());
  CHECK(empty.files.empty());
  CHECK(empty.history.now.plan == Plan{});
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(saved_file(repo, "plan.json") == write_plan_json(empty.files, empty.history.now));
  REQUIRE(run_git(repo.path(), {"stash", "pop", "-q"}).status == 0);
  CHECK(opened(repo.path()).history.now == session.history.now);
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(saved_file(repo, "plan.json") == snapshot);
}
}
