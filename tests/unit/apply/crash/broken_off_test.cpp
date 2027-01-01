#include <doctest/doctest.h>

#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "apply/prepared.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/change/change_in.hpp"
#include "git/write/written.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
struct Before {
  std::string head{};
  std::string index{};
  std::string left_out{};
  std::string tree{};
  SavedPlan saved{};
};

struct Seen {
  std::size_t shots{};
  std::size_t old{};
  std::size_t moved{};
  std::size_t finished{};
};

Folder changed_repo() {
  Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  write_file(repo.path() + "/b.txt", "b\n");
  write_file(repo.path() + "/c.txt", "c\n");
  committed(repo.path(), "base");
  write_file(repo.path() + "/a.txt", "a\nmore\n");
  write_file(repo.path() + "/b.txt", "b\nmore\n");
  write_file(repo.path() + "/new.txt", "new\n");
  write_file(repo.path() + "/c.txt", "c\nstaged\n");
  said(repo.path(), {"add", "a.txt", "c.txt"});
  write_file(repo.path() + "/c.txt", "c\nmore\n");
  return repo;
}

std::string shot(const Folder& repo, const Folder& shots) {
  return "if [ -f '" + shots.path() + "/on' ]; then\n  n=$(ls '" + shots.path() +
         "' | wc -l)\n  cp -R '" + repo.path() + "' '" + shots.path() + "/'$((n + 0))\nfi\n";
}

std::string state_of(const std::string& folder) {
  std::string state{};
  for (const std::string name : {"index", "refs/heads/main", "pickygit/ops.jsonl"}) {
    state += file_text(folder + "/.git/" + name) + '\0';
  }
  return state;
}

Seen check_shots(const Folder& shots, const Before& before) {
  remove_file(shots.path() + "/on");
  Seen seen{};
  std::set<std::string> states{};
  for (const std::string& name : names_in(shots.path())) {
    const std::string folder = shots.path() + "/" + name;
    ++seen.shots;
    if (!states.insert(state_of(folder)).second) {
      continue;
    }
    CAPTURE(name);
    const bool moved = head_of(folder) != before.head;
    const Session session = opened(folder);
    CHECK(change_in(folder).tree == before.tree);
    if (moved) {
      CHECK(said(folder, {"rev-parse", "refs/pickygit/backup/1"}) == before.head);
      CHECK(said(folder, {"diff", "--cached", "--name-only"}) == "c.txt");
      CHECK(said(folder, {"ls-files", "-s", "c.txt"}) == before.left_out);
      CHECK(session.changes().files.size() == 1);
    } else {
      CHECK(said(folder, {"for-each-ref", "--format=%(refname)"}) == "refs/heads/main");
      CHECK(said(folder, {"write-tree"}) == before.index);
      CHECK(session.saved() == before.saved);
      CHECK(session.notice().empty());
    }
    seen.old += moved ? 0U : 1U;
    seen.moved += moved ? 1U : 0U;
    seen.finished += session.notice().empty() ? 0U : 1U;
    CHECK(opened(folder).notice().empty());
  }
  return seen;
}

Session left_out_c(const Folder& repo) {
  Session session = opened(repo.path());
  took(session, Edit{Move{.pieces = named(session.changes().files, {"c.txt:1"}), .to = left_out}});
  return session;
}

Before before_of(const Folder& repo, const Session& session) {
  return {.head = head_of(repo.path()),
          .index = said(repo.path(), {"write-tree"}),
          .left_out = said(repo.path(), {"ls-files", "-s", "c.txt"}),
          .tree = change_in(repo.path()).tree,
          .saved = session.saved()};
}
}

TEST_CASE("a pickygit of its own applies the plan" * doctest::skip()) {
  Session session = opened(environment("PICKYGIT_TEST_REPO").value_or(""));
  CHECK(message_of(apply(session, prepared(session))) == "(no error)");
}

TEST_CASE("pickygit gone while git moves the branch or writes the index loses nothing") {
  const Folder repo = changed_repo();
  const Folder shots = temp_folder();
  Session session = left_out_c(repo);
  const Before before = before_of(repo, session);
  const Preparation preparation = prepared(session);
  for (const std::string hook : {"reference-transaction", "post-index-change"}) {
    hooked(repo.path(), hook, shot(repo, shots) + "exit 0\n");
  }
  write_file(shots.path() + "/on", "");
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  const Seen seen = check_shots(shots, before);
  CHECK(seen.old > 0);
  CHECK(seen.moved > 1);
  CHECK(seen.finished > 0);
}

TEST_CASE("pickygit gone before any one of apply's git commands loses nothing") {
  if (!posix()) {
    return;
  }
  const Folder repo = changed_repo();
  const Folder shots = temp_folder();
  const Folder programs = temp_folder();
  make_script(programs.path() + "/git", "#!/bin/sh\n" + shot(repo, shots) + "exec '" +
                                            git_in(repo.path()).program + "' \"$@\"\n");
  const Variables path({{"PATH", joined({programs.path(), environment("PATH").value_or("")})}});
  Session session = left_out_c(repo);
  const Before before = before_of(repo, session);
  const Preparation preparation = prepared(session);
  write_file(shots.path() + "/on", "");
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  const Seen seen = check_shots(shots, before);
  CHECK(seen.shots > 20);
  CHECK(seen.old > 1);
  CHECK(seen.moved > 1);
  CHECK(seen.finished > 0);
}
}
