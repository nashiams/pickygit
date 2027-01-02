#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <string>

#include "app/session.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "sessions.hpp"

namespace pickygit {
namespace {
SavedPlan after_a_change(const Folder& repo) {
  write_file(repo.path() + "/doc/new.md", "one\n");
  return opened(repo.path()).saved();
}

SavedPlan on_a_first_run(const Folder& repo) {
  remove_file(repo.path() + "/.git/pickygit/ops.jsonl");
  return opened(repo.path()).saved();
}
}

TEST_CASE("a plan another version made and nobody edited is planned anew when the files change") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  const SavedPlan own = session.saved();
  took(session, Edit{Move{.pieces = {Piece{.slot = 0}, Piece{.slot = 1}}, .to = in(0)}});
  SavedPlan other = session.saved();
  REQUIRE(other.plan.commits.size() < own.plan.commits.size());
  other.version = own.version;
  write_file(repo.path() + "/.git/pickygit/ops.jsonl", plan_line(session, other));
  REQUIRE(opened(repo.path()).saved() == other);
  const SavedPlan anew = after_a_change(repo);
  CHECK(anew == on_a_first_run(repo));
}

TEST_CASE("a plan whose edit was undone is planned anew when the files change") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, Edit{Reword{.commit = 0, .title = "feat: one"}});
  took(session, Undo{});
  const SavedPlan anew = after_a_change(repo);
  CHECK(anew == on_a_first_run(repo));
}

TEST_CASE("a plan nobody edited costs no more git starts after a change than a first run" *
          doctest::skip(!posix())) {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  const Folder fake = temp_folder();
  const std::string program = git_in(repo.path()).program;
  const std::string log = fake.path() + "/log";
  make_script(fake.path() + "/git",
              "#!/bin/sh\necho start >> '" + log + "'\nexec '" + program + "' \"$@\"\n");
  const Variables path(
      {{"PATH", joined({fake.path(), program.substr(0, program.find_last_of('/'))})}});
  const auto starts = [&](const std::string& text) {
    write_file(repo.path() + "/doc/new.md", text);
    write_file(log, "");
    opened(repo.path());
    return std::ranges::count(file_text(log), '\n');
  };
  const auto first = starts("one\n");
  CHECK(first > 10);
  CHECK(starts("two\n") == first);
  Session session = opened(repo.path());
  took(session, Edit{Reword{.commit = 0, .title = "feat: one"}});
  CHECK(starts("three\n") == first + 5);
}

TEST_CASE("a plan carried over keeps its edits when the files change a second time") {
  const Folder repo = real_change("cobra", "4f9ef8cdbb..ceb39aba25");
  Session session = opened(repo.path());
  took(session, Edit{Reword{.commit = 0, .title = "feat: one"}});
  for (const std::uint64_t version : {std::uint64_t{3}, std::uint64_t{4}}) {
    write_file(repo.path() + "/doc/new.md", std::to_string(version));
    const SavedPlan carried = opened(repo.path()).saved();
    CHECK(carried.version == version);
    CHECK(carried.plan.commits[0].title == "feat: one");
  }
}
}
