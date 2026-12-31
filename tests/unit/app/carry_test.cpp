#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "app/session.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
using Laid = std::vector<std::string>;

Session gathered(const std::string& folder, const Spot& to) {
  Session session = opened(folder);
  std::vector<Piece> all;
  for (std::uint32_t slot = 0; slot < session.slots.size(); ++slot) {
    all.push_back(Piece{.slot = slot});
  }
  took(session, Edit{Move{.pieces = all, .to = to}});
  return session;
}

Session arranged(const std::string& folder, const std::vector<std::string>& own) {
  Session session = gathered(folder, in(0));
  took(session, Edit{MoveToNew{.pieces = named(session.files, own), .below = 1}});
  took(session, Edit{MarkReviewed{.commit = 0, .reviewed = true}});
  took(session, Edit{MarkReviewed{.commit = 1, .reviewed = true}});
  return session;
}

void replace_text(const std::string& path, std::string_view from, std::string_view to) {
  std::string text = file_text(path);
  const std::size_t at = text.find(from);
  REQUIRE(at != std::string::npos);
  write_file(path, text.replace(at, from.size(), to));
}

Laid laid(const Session& session) { return laid_out(session.files, session.history.now.plan); }

Session carried_over(const Folder& repo, const Session& before) {
  Session after = opened(repo.path());
  CHECK(after.history.now.version == before.history.now.version + 1);
  CHECK(after.history.now.tree != before.history.now.tree);
  CHECK(file_text(repo.path() + "/.git/pickygit/ops.jsonl") ==
        write_plan_json(after.files, after.slots, after.history.now));
  return after;
}

const std::string app = "src/flask/app.py";
const std::string rest =
    " src/flask/app.py:745 src/flask/testing.py:177 tests/test_basic.py:1910 "
    "tests/test_testing.py:171";
const Laid flask_start{"#1 src/flask/app.py:12 src/flask/app.py:721" + rest,
                       "#2 src/flask/app.py:731"};

Session flask_session(const Folder& repo) {
  const Session session = arranged(repo.path(), {"src/flask/app.py:731"});
  REQUIRE(laid(session) == flask_start);
  REQUIRE(marks_of(session) == std::vector<bool>{true, true});
  return session;
}
}

TEST_CASE("a line added to a hunk is unplaced, and the commit holding the hunk loses its mark") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const Session before = flask_session(repo);
  replace_text(repo.path() + "/" + app, "            sn_port = server_url.port\n",
               "            sn_port = server_url.port\n            sn_path = server_url.path\n");
  const Session after = carried_over(repo, before);
  CHECK(laid(after) == Laid{"#1 src/flask/app.py:12 src/flask/app.py:721/1-4" + rest,
                            "#2 src/flask/app.py:731", "unplaced src/flask/app.py:721/5"});
  CHECK(marks_of(after) == std::vector<bool>{false, true});
}

TEST_CASE("two hunks joined by an edit keep their lines, and the new lines are unplaced") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const Session before = flask_session(repo);
  replace_text(repo.path() + "/" + app, "host = \"127.0.0.1\"", "host = \"localhost\"");
  const Session after = carried_over(repo, before);
  CHECK(laid(after) == Laid{"#1 src/flask/app.py:12 src/flask/app.py:721/1-4" + rest,
                            "#2 src/flask/app.py:721/7-10", "unplaced src/flask/app.py:721/5-6"});
  CHECK(marks_of(after) == std::vector<bool>{false, false});
}

TEST_CASE("a hunk that only moved keeps its place and its mark") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const Session before = flask_session(repo);
  replace_text(repo.path() + "/" + app, "from __future__ import annotations\n",
               "from __future__ import annotations\n# moved\n");
  const Session after = carried_over(repo, before);
  CHECK(laid(after) == Laid{flask_start[0], flask_start[1], "unplaced src/flask/app.py:1"});
  CHECK(marks_of(after) == std::vector<bool>{true, true});
}

TEST_CASE("a renamed file keeps its place") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const Session before = flask_session(repo);
  move_file(repo.path() + "/tests/test_testing.py", repo.path() + "/tests/test_client.py");
  const Session after = carried_over(repo, before);
  CHECK(laid(after) ==
        Laid{"#1 src/flask/app.py:12 src/flask/app.py:721 src/flask/app.py:745 "
             "src/flask/testing.py:177 tests/test_basic.py:1910 tests/test_client.py:171",
             "#2 src/flask/app.py:731"});
  CHECK(marks_of(after) == std::vector<bool>{true, true});
}

TEST_CASE("a file renamed whole, with no lines, keeps its place and mark when renamed again") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  move_file(repo.path() + "/src/flask/signals.py", repo.path() + "/src/flask/events.py");
  const Session before = arranged(repo.path(), {"src/flask/events.py:0"});
  const Laid first{"#1 src/flask/app.py:12 src/flask/app.py:721 src/flask/app.py:731" + rest,
                   "#2 src/flask/events.py:0"};
  REQUIRE(laid(before) == first);
  move_file(repo.path() + "/src/flask/events.py", repo.path() + "/src/flask/hooks.py");
  const Session after = carried_over(repo, before);
  CHECK(laid(after) == Laid{first[0], "#2 src/flask/hooks.py:0"});
  CHECK(marks_of(after) == std::vector<bool>{true, true});
}

TEST_CASE("a binary file renamed keeps its place and mark" * doctest::test_suite("heavy")) {
  const Folder repo = real_change("flask", "65b0eef303..b17bb9ed56");
  const std::string from = "docs/_static/pycharm-run-config.png";
  const std::string to = "docs/_static/run-config.png";
  const Session before = arranged(repo.path(), {from + ":0"});
  const Laid shown = laid(before);
  REQUIRE(shown.size() == 2);
  REQUIRE(shown[1] == "#2 " + from + ":0");
  move_file(repo.path() + "/" + from, repo.path() + "/" + to);
  const Session after = carried_over(repo, before);
  CHECK(laid(after) == Laid{shown[0], "#2 " + to + ":0"});
  CHECK(marks_of(after) == std::vector<bool>{true, true});
}

TEST_CASE("one line fixed in a new file is unplaced, and only that line") {
  const Folder repo = real_change("ripgrep", "f831189dc5..574b20493b");
  const std::string path = "cliff.toml";
  const Session before = arranged(repo.path(), {path + ":0"});
  REQUIRE(laid(before)[1] == "#2 " + path + ":0");
  replace_text(repo.path() + "/" + path, "A Tera template", "One template");
  const Session after = carried_over(repo, before);
  const Laid shown = laid(after);
  REQUIRE(shown.size() == 3);
  CHECK(shown[0] == laid(before)[0]);
  CHECK(shown[1] == "#2 " + path + ":0/1-8,10-101");
  CHECK(shown[2] == "unplaced " + path + ":0/9");
  CHECK(marks_of(after) == std::vector<bool>{true, false});
}

TEST_CASE("twin hunks: the first reverted takes its lines away, the second keeps its place") {
  std::string same;
  std::string twins;
  for (int line = 1; line <= 30; ++line) {
    const bool twin = line == 5 || line == 25;
    same += twin ? "same\n" : "line " + std::to_string(line) + "\n";
    twins += twin ? "twin\n" : "line " + std::to_string(line) + "\n";
  }
  const auto commit = [](const std::string& other, const std::string& text) {
    return "commit refs/heads/main\ncommitter Pickygit <pickygit@example.com> 1700000000 +0000\n"
           "data 4\nbase\nM 100644 inline other.txt\ndata " +
           std::to_string(other.size()) + "\n" + other + "\nM 100644 inline twins.txt\ndata " +
           std::to_string(text.size()) + "\n" + text + "\n";
  };
  const Folder repo = fixture_from(commit("a\nb\nc\n", same) + "\n" + commit("a\nB\nc\n", twins));
  const Session before = arranged(repo.path(), {"twins.txt:22"});
  REQUIRE(laid(before) == Laid{"#1 other.txt:1 twins.txt:2", "#2 twins.txt:22"});
  replace_text(repo.path() + "/twins.txt", "twin", "same");
  const Session after = carried_over(repo, before);
  CHECK(laid(after) == Laid{"#1 other.txt:1", "#2 twins.txt:22"});
  CHECK(marks_of(after) == std::vector<bool>{false, true});
}

TEST_CASE("work put away beside a new file and brought back is planned as on a first run") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  flask_session(repo);
  write_file(repo.path() + "/new.txt", "new\n");
  REQUIRE(run_git(repo.path(), {"stash", "-q"}).status == 0);
  CHECK(laid(opened(repo.path())) == Laid{"#1 new.txt:0"});
  REQUIRE(run_git(repo.path(), {"stash", "pop", "-q"}).status == 0);
  const Session back = opened(repo.path());
  remove_file(repo.path() + "/.git/pickygit/ops.jsonl");
  CHECK(back.history.now == opened(repo.path()).history.now);
}

TEST_CASE("a change left out whole stays left out, and a line added to it is unplaced") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const Session before = gathered(repo.path(), left_out);
  const Laid whole{"left out src/flask/app.py:12 src/flask/app.py:721 src/flask/app.py:731" + rest};
  REQUIRE(laid(before) == whole);
  replace_text(repo.path() + "/" + app, "from __future__ import annotations\n",
               "from __future__ import annotations\n# moved\n");
  CHECK(laid(carried_over(repo, before)) == Laid{"unplaced src/flask/app.py:1", whole[0]});
}
}
