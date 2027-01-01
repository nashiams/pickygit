#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <expected>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/group/group.hpp"
#include "core/json/plan_json.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "sessions.hpp"

namespace pickygit {
namespace {
std::string saved_file(const Folder& repo, const std::string& name) {
  return file_text(repo.path() + "/.git/pickygit/" + name);
}

std::vector<std::string> kept_in(const std::string& folder) {
  std::vector<std::string> names = names_in(folder);
  std::ranges::transform(names, names.begin(), unnumbered);
  return names;
}

SavedPlan start_of(const Session& session) {
  const std::vector<ChangedFile>& files = session.changes().files;
  const Result<Sample> sample =
      read_sample(session.repo(), Uncommitted{.base = session.saved().base});
  REQUIRE(sample);
  return SavedPlan{.base = session.saved().base,
                   .tree = session.saved().tree,
                   .version = 1,
                   .plan = plan(files, changed_words(files, sample->texts), links_of(files))};
}

constexpr int access_denied = 5;
const std::string denied = std::make_error_code(std::errc::permission_denied).message();
const std::string is_folder = system_reason(std::errc::is_a_directory, access_denied);
const Edit reword{Reword{.commit = 0, .title = "feat: one"}};
const Edit note{SetNote{.commit = 0, .note = "why"}};
}

TEST_CASE("line 1 of ops.jsonl is the start plan, plan.json is the same, git status is unchanged") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  const std::string status = run_git(repo.path(), {"status", "--porcelain"}).out;
  const Session session = opened(repo.path());
  CHECK(session.saved() == start_of(session));
  CHECK(saved_file(repo, "ops.jsonl") == plan_line(session, start_of(session)));
  const std::string bytes = saved_file(repo, "plan.json");
  CHECK(bytes == saved_file(repo, "ops.jsonl"));
  CHECK(bytes.ends_with('\n'));
  CHECK(bytes.find('\n') == bytes.size() - 1);
  CHECK(bytes.find('\r') == std::string::npos);
  CHECK(kept_in(repo.path() + "/.git/pickygit") ==
        std::vector<std::string>{"files.index", "files.index.log", "ops.jsonl", "plan.json",
                                 "plan.lock"});
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == status);
  CHECK(opened(repo.path()).saved().plan == session.saved().plan);
}

TEST_CASE("each edit appends its line and rewrites plan.json; the next pickygit replays the log") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  std::string log = saved_file(repo, "ops.jsonl");
  for (const Step& step : {Step{Edit{Move{.pieces = {Piece{.slot = 0}}, .to = unplaced}}},
                           Step{reword}, Step{Undo{}}}) {
    log += step_line(session, session.saved().version, step);
    took(session, step);
    CHECK(saved_file(repo, "ops.jsonl") == log);
    CHECK(saved_file(repo, "plan.json") == plan_line(session, session.saved()));
  }
  CHECK(session.saved().version == 4);
  Session again = opened(repo.path());
  CHECK(again.saved() == session.saved());
  took(again, Redo{});
  CHECK(again.saved().plan.commits[0].title == "feat: one");
  const std::string redone = saved_file(repo, "ops.jsonl");
  took(again, reword);
  CHECK(saved_file(repo, "ops.jsonl") == redone);
  CHECK(again.saved().version == 5);
}

TEST_CASE("a torn last line is cut before the next edit is written") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string kept = saved_file(repo, "ops.jsonl");
  const std::string log = repo.path() + "/.git/pickygit/ops.jsonl";
  write_file(log, kept + R"({"who":"user","before":2,"af)");
  set_read_only(log, true);
  const std::string refused = usage_error(Session::open(repo.path()));
  set_read_only(log, false);
  CHECK(refused == "cannot write .git/pickygit/ops.jsonl: " +
                       system_reason(std::errc::permission_denied, access_denied));
  Session again = opened(repo.path());
  CHECK(saved_file(repo, "ops.jsonl") == kept);
  CHECK(again.saved() == session.saved());
  set_read_only(log, true);
  const Result<Session> whole = Session::open(repo.path());
  set_read_only(log, false);
  CHECK((whole ? std::string() : whole.error().message) == "");
  CHECK((whole && whole->saved() == again.saved()));
  took(again, note);
  CHECK(saved_file(repo, "ops.jsonl") == kept + step_line(again, 2, note));
}

TEST_CASE("a bad line before the last keeps the edits before it and drops the rest") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const SavedPlan first = session.saved();
  const std::string kept = saved_file(repo, "ops.jsonl");
  took(session, note);
  const std::string rest = saved_file(repo, "ops.jsonl").substr(kept.size());
  write_file(repo.path() + "/.git/pickygit/ops.jsonl", kept + "{\n" + rest);
  const Session again = opened(repo.path());
  CHECK(again.saved() == first);
  CHECK(saved_file(repo, "ops.jsonl") == kept);
}

TEST_CASE("an edit made after another pickygit changed the log is dropped, and the log loaded") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session one = opened(repo.path());
  Session two = opened(repo.path());
  took(one, reword);
  CHECK(usage_error(two.take(note)) == "the plan changed in another pickygit; press again");
  CHECK(two.saved() == one.saved());
  took(two, note);
  CHECK(saved_file(repo, "ops.jsonl") ==
        plan_line(one, start_of(one)) + step_line(one, 1, reword) + step_line(one, 2, note));
}

TEST_CASE("a lock held for 2 s stops the edit; one let go sooner does not") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  const std::string lock = repo.path() + "/.git/pickygit/plan.lock";
  const int held = hold(lock);
  const std::size_t files = posix() ? names_in("/dev/fd").size() : 0;
  const std::string log = saved_file(repo, "ops.jsonl");
  const auto began = std::chrono::steady_clock::now();
  CHECK(usage_error(session.take(reword)) ==
        "cannot write .git/pickygit/plan.lock: another pickygit is writing; try again when it's "
        "done");
  const auto waited = std::chrono::steady_clock::now() - began;
  CHECK(waited >= std::chrono::milliseconds(1900));
  CHECK(waited < std::chrono::milliseconds(2900));
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.saved().version == 1);
  CHECK((posix() ? names_in("/dev/fd").size() : 0) == files);
  std::thread other([held] {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    CHECK(let_go(held));
  });
  const Result<void> taken = session.take(reword);
  other.join();
  CHECK((taken ? std::string() : taken.error().message) == "");
  CHECK(session.saved().version == 2);
}

TEST_CASE("a lock that can't be opened gives the system's reason and changes nothing") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  const std::string lock = repo.path() + "/.git/pickygit/plan.lock";
  remove_file(lock);
  write_file(lock + "/keep", "");
  CHECK(usage_error(session.take(reword)) == "cannot write .git/pickygit/plan.lock: " + is_folder);
  CHECK(session.saved().version == 1);
}

TEST_CASE("a disk error leaves the plan and the log as they were") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  const std::string folder = repo.path() + "/.git/pickygit/";
  const std::string log = saved_file(repo, "ops.jsonl");
  write_file(folder + "plan.json.tmp/keep", "");
  CHECK(usage_error(session.take(reword)) == "cannot write .git/pickygit/plan.json: " + not_empty);
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.saved() == start_of(session));
  remove_file(folder + "plan.json.tmp/keep");
  remove_file(folder + "plan.json.tmp");
  set_read_only(folder + "ops.jsonl", true);
  const std::string refused = usage_error(session.take(reword));
  set_read_only(folder + "ops.jsonl", false);
  CHECK(refused == "cannot write .git/pickygit/ops.jsonl: " + denied);
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(session.saved() == start_of(session));
  took(session, reword);
  CHECK(saved_file(repo, "ops.jsonl") == log + step_line(session, 1, reword));
  CHECK(opened(repo.path()).saved() == session.saved());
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
    CHECK(usage_error(Session::open(repo.path())) == message);
    const bool logged = name.starts_with("plan");
    std::vector<std::string> names{name, "plan.lock"};
    if (logged) {
      names.insert(names.begin(), "ops.jsonl");
    }
    if (name != "ops.jsonl") {
      names.insert(names.begin(), {"files.index", "files.index.log"});
    }
    CHECK(kept_in(folder) == names);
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
  CHECK(usage_error(Session::open(folder)) == "cannot write " +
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
  CHECK(pruned.saved() == start_of(pruned));
  CHECK(saved_file(repo, "ops.jsonl") == plan_line(pruned, start_of(pruned)));
  Session edited = opened(repo.path());
  took(edited, reword);
  std::string log = saved_file(repo, "ops.jsonl");
  const std::string id = "\"doc/new.md:0\"";
  REQUIRE(log.find(id) < log.find('\n'));
  log.replace(log.find(id), id.size(), "\"doc/gone.md:0\"");
  write_file(repo.path() + "/.git/pickygit/ops.jsonl", log);
  write_file(repo.path() + "/doc/new.md", "three\n");
  const Session misfit = opened(repo.path());
  CHECK(misfit.saved() == start_of(misfit));
  CHECK(saved_file(repo, "ops.jsonl") == plan_line(misfit, start_of(misfit)));
  Session carried_over = opened(repo.path());
  took(carried_over, reword);
  CHECK(run_git(repo.path(), {"-c", "user.name=pickygit", "-c", "user.email=pickygit@example.com",
                              "commit", "-q", "--allow-empty", "-m", "empty"})
            .status == 0);
  const Session moved = opened(repo.path());
  CHECK(moved.saved() == start_of(moved));
  CHECK(moved.saved().base != session.saved().base);
}

TEST_CASE("a pickygit waiting for the lock reads nothing, and two opened at once lose nothing") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string folder = repo.path() + "/.git/pickygit/";
  const std::string log = saved_file(repo, "ops.jsonl");
  write_file(folder + "files.left", "");
  const int held = hold(folder + "plan.lock");
  const Error waiting{Exit::usage, "not opened"};
  std::vector<Result<Session>> both(2, std::unexpected(waiting));
  std::vector<std::thread> threads;
  for (Result<Session>& each : both) {
    threads.emplace_back([&each, &repo] { each = Session::open(repo.path()); });
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  CHECK(path_exists(folder + "files.left"));
  CHECK(let_go(held));
  for (std::thread& each : threads) {
    each.join();
  }
  for (const Result<Session>& each : both) {
    CHECK((each ? each->saved() == session.saved()
                : usage_error(each) == "cannot write .git/pickygit/plan.lock: another pickygit "
                                       "is writing; try again when it's done"));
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
  const std::string refused = usage_error(Session::open(repo.path()));
  const std::string taken = usage_error(session.take(note));
  set_write_only(log, false);
  CHECK(refused == "cannot read .git/pickygit/ops.jsonl: " + denied);
  CHECK(taken == refused);
  CHECK(saved_file(repo, "ops.jsonl") == kept);
  CHECK(opened(repo.path()).saved() == session.saved());
}

TEST_CASE("plan.json left behind the log is written on the next open, and one in step is left") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, reword);
  const std::string folder = repo.path() + "/.git/pickygit/";
  write_file(repo.path() + "/doc/new.md", "one\n");
  write_file(folder + "plan.json.tmp/keep", "");
  CHECK(usage_error(Session::open(repo.path())) ==
        "cannot write .git/pickygit/plan.json: " + not_empty);
  remove_file(folder + "plan.json.tmp/keep");
  remove_file(folder + "plan.json.tmp");
  const Session carried_over = opened(repo.path());
  CHECK(carried_over.saved().version == 3);
  CHECK(saved_file(repo, "plan.json") == plan_line(carried_over, carried_over.saved()));
  write_file(folder + "ops.jsonl",
             saved_file(repo, "ops.jsonl") + step_line(carried_over, 3, note));
  const Session appended = opened(repo.path());
  CHECK(appended.saved().plan.commits[0].note == "why");
  CHECK(saved_file(repo, "plan.json") == plan_line(appended, appended.saved()));
  write_file(folder + "plan.json.tmp/keep", "");
  CHECK(opened(repo.path()).saved() == appended.saved());
}

TEST_CASE("a plan nobody changed is planned again when the files change, not carried over") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  opened(repo.path());
  write_file(repo.path() + "/doc/new.md", "one\n");
  const Session again = opened(repo.path());
  CHECK(again.saved() == start_of(again));
  CHECK(saved_file(repo, "ops.jsonl") == plan_line(again, start_of(again)));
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
  CHECK(empty.changes().files.empty());
  CHECK(empty.saved().plan == Plan{});
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(saved_file(repo, "plan.json") == plan_line(empty, empty.saved()));
  REQUIRE(run_git(repo.path(), {"stash", "pop", "-q"}).status == 0);
  CHECK(opened(repo.path()).saved() == session.saved());
  CHECK(saved_file(repo, "ops.jsonl") == log);
  CHECK(saved_file(repo, "plan.json") == snapshot);
}
}
