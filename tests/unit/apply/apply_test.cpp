#include <doctest/doctest.h>

#include <algorithm>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/change/change_in.hpp"
#include "git/write/written.hpp"
#include "prepared.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
using Changed = std::map<std::string, std::vector<std::string>>;

void keep_changed(Changed& changed, const FileDiff& file, const Hunk& hunk,
                  const std::vector<std::uint32_t>& chosen) {
  std::uint32_t number{};
  for (const std::string& line : hunk.lines) {
    if (line.starts_with('+') || line.starts_with('-')) {
      if (chosen.empty() || std::ranges::contains(chosen, number)) {
        changed[file.new_path].push_back(line);
      }
      ++number;
    }
  }
}

std::vector<Changed> planned_changes(const Session& session) {
  const std::vector<ChangedFile>& files = session.changes().files;
  const std::vector<Slot> slots = slots_of(files);
  std::vector<Changed> commits(session.saved().plan.commits.size());
  for (const auto& [spot, pieces] : pieces_of(session.saved().plan)) {
    for (const Piece& piece : pieces) {
      const Slot& slot = slots[piece.slot];
      const FileDiff& file = files[slot.file].diff;
      REQUIRE(slot.hunk);
      if (spot.held == Held::commit) {
        keep_changed(commits[spot.commit], file, file.hunks[*slot.hunk], piece.lines);
      }
    }
  }
  return commits;
}

std::vector<Changed> written_changes(const std::string& folder, const std::string& from) {
  std::vector<Changed> commits{};
  std::istringstream ids(said(folder, {"rev-list", "--reverse", from + "..HEAD"}));
  for (std::string id{}; std::getline(ids, id);) {
    const Result<std::string> diff =
        diff_trees(repo_of(folder), Uncommitted{.base = id + "^", .tree = id}, 0);
    REQUIRE(diff);
    const std::optional<std::vector<FileDiff>> files = parse_diff(*diff);
    REQUIRE(files);
    Changed& changed = commits.emplace_back();
    for (const FileDiff& file : *files) {
      for (const Hunk& hunk : file.hunks) {
        keep_changed(changed, file, hunk, {});
      }
    }
  }
  return commits;
}
}

TEST_CASE("an apply writes each planned commit on the branch and leaves every file as it was") {
  const Folder repo = own_change();
  said(repo.path(), {"checkout", "-q", "-B", "topic"});
  said(repo.path(), {"add", "command_test.go"});
  Session session = opened(repo.path());
  took(session, Edit{Move{.pieces = named(session.changes().files, {"completions_test.go:2899"}),
                          .to = in(0)}});
  took(session, Edit{Reword{.commit = 0, .title = "fix: one", .body = "why\nit matters"}});
  const std::vector<Changed> planned = planned_changes(session);
  const std::string from = head_of(repo.path());
  const std::string tree = change_in(repo.path()).tree;
  const std::int64_t time = file_time(repo.path() + "/command_test.go");
  CHECK(apply(session, prepared(session)) == "refs/pickygit/backup/1");
  CHECK((written_changes(repo.path(), from) == planned));
  CHECK(said(repo.path(), {"log", "--reverse", "--format=%s", from + "..HEAD"}) ==
        "fix: one\nUpdate .golangci\nUpdate completions_test\nUpdate completions\nUpdate md_docs\n"
        "Update yaml_docs");
  CHECK(said(repo.path(), {"log", "-1", "--format=%B", "HEAD~5"}) == "fix: one\n\nwhy\nit matters");
  CHECK(said(repo.path(), {"symbolic-ref", "HEAD"}) == "refs/heads/topic");
  CHECK(said(repo.path(), {"rev-parse", "refs/pickygit/backup/1"}) == from);
  CHECK(said(repo.path(), {"rev-parse", "HEAD^{tree}"}) == tree);
  CHECK(change_in(repo.path()).tree == tree);
  CHECK(file_time(repo.path() + "/command_test.go") == time);
  CHECK(status_of(repo.path()).empty());
  CHECK(session.changes().files.empty());
}

TEST_CASE("an apply that ends normally is not called broken off, not then and not at a new start") {
  const Folder repo = own_change();
  said(repo.path(), {"add", "command_test.go"});
  Session session = opened(repo.path());
  applied(session);
  CHECK(session.notice().empty());
  CHECK(opened(repo.path()).notice().empty());
}

TEST_CASE("the part of a file that is left out stays in it, unstaged, and is the next plan") {
  const Folder repo = own_change();
  said(repo.path(), {"add", "-A"});
  Session session = opened(repo.path());
  took(session,
       Edit{Move{.pieces = named(session.changes().files, {".golangci.yml:30"}), .to = left_out}});
  const std::vector<Changed> planned = planned_changes(session);
  const std::string from = head_of(repo.path());
  const std::string tree = change_in(repo.path()).tree;
  applied(session);
  CHECK((written_changes(repo.path(), from) == planned));
  CHECK(change_in(repo.path()).tree == tree);
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == " M .golangci.yml\n");
  REQUIRE(session.changes().files.size() == 1);
  CHECK(session.changes().files[0].diff.hunks.size() == 1);
  CHECK(session.saved().plan.commits.size() == 1);
  CHECK(opened(repo.path()).saved() == session.saved());
  applied(session);
  CHECK(status_of(repo.path()).empty());
  CHECK(said(repo.path(), {"rev-parse", "HEAD^{tree}"}) == tree);
}

TEST_CASE("a change scattered over many commits gives each commit its lines and no others") {
  const Folder repo = own_change();
  Session session = opened(repo.path());
  const std::vector<Slot> slots = slots_of(session.changes().files);
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    const auto commits = static_cast<std::uint32_t>(session.saved().plan.commits.size());
    took(session, Edit{Move{.pieces = {Piece{.slot = slot}}, .to = in(slot * 5 % commits)}});
    if (slots[slot].signs.size() > 2) {
      took(session, Edit{Move{.pieces = {Piece{.slot = slot, .lines = {1, 2}}},
                              .to = in((slot * 5 + 3) % commits)}});
    }
  }
  const std::vector<Changed> planned = planned_changes(session);
  const std::string from = head_of(repo.path());
  const std::string tree = change_in(repo.path()).tree;
  applied(session);
  CHECK((written_changes(repo.path(), from) == planned));
  CHECK(said(repo.path(), {"rev-parse", "HEAD^{tree}"}) == tree);
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("an old file mode in the repo is no difference from the files") {
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  write_file(repo.path() + "/b.txt", "b\n");
  committed(repo.path(), "base");
  const std::string listed = run_git(repo.path(), {"ls-tree", "HEAD"}).out;
  const std::string old = "100664" + listed.substr(listed.find(' '));
  const std::string tree = said(repo.path(), {"mktree"}, old);
  const std::string base = said(repo.path(), {"commit-tree", "-m", "old", tree});
  said(repo.path(), {"reset", "-q", "--soft", base});
  write_file(repo.path() + "/b.txt", "b\nmore\n");
  Session session = opened(repo.path());
  CHECK(session.changes().files.size() == 1);
  applied(session);
  CHECK(said(repo.path(), {"rev-parse", "HEAD^{tree}"}) != change_in(repo.path()).tree);
  CHECK(said(repo.path(), {"rev-parse", "HEAD~1"}) == base);
  CHECK(status_of(repo.path()).empty());
  CHECK(session.changes().files.empty());
}

TEST_CASE("commits that don't give the person's files are a bug, and nothing is written") {
  if (!posix()) {
    return;
  }
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  const std::string head = committed(repo.path(), "base");
  write_file(repo.path() + "/a.txt", "a\nmore\n");
  const Folder programs = temp_folder();
  make_script(
      programs.path() + "/git",
      "#!/bin/sh\ncase \" $* \" in *\" fast-import \"*)\n  sed 's/^M 100644 /M 100755 /' | '" +
          git_in(repo.path()).program + "' \"$@\"\n  exit ;;\nesac\nexec '" +
          git_in(repo.path()).program + "' \"$@\"\n");
  const Variables path({{"PATH", joined({programs.path(), environment("PATH").value_or("")})}});
  Preparation preparation(opened(repo.path()));
  const Result<void> result = worked(preparation);
  REQUIRE(!result);
  CHECK(result.error().exit == Exit::bug);
  CHECK(result.error().message == "the planned commits do not give your files");
  CHECK(head_of(repo.path()) == head);
}

TEST_CASE("a split that git's answer does not prove is a bug, and nothing is written") {
  if (!posix()) {
    return;
  }
  const Folder repo = empty_repo();
  const std::string middle(40, '\n');
  write_file(repo.path() + "/a.txt", "one\n" + middle + "two\n");
  const std::string head = committed(repo.path(), "base");
  write_file(repo.path() + "/a.txt", "ONE\n" + middle + "TWO\n");
  const Folder programs = temp_folder();
  const std::string real = "'" + git_in(repo.path()).program + "' \"$@\"";
  make_script(programs.path() + "/git",
              "#!/bin/sh\ncase \" $* \" in *\" cat-file --batch \"*)\n  " + real +
                  " | sed 's/^ONE$/ODD/'\n  exit ;;\nesac\nexec " + real + "\n");
  const Variables path({{"PATH", joined({programs.path(), environment("PATH").value_or("")})}});
  Session session = opened(repo.path());
  took(session, Edit{Move{.pieces = {Piece{.slot = 0}}, .to = left_out}});
  Preparation preparation(session);
  const Result<void> result = worked(preparation);
  REQUIRE(!result);
  CHECK(result.error().exit == Exit::bug);
  CHECK(result.error().message == "cannot split a.txt as planned");
  CHECK(head_of(repo.path()) == head);
}

TEST_CASE("binary, renamed, deleted and new files are written as they are") {
  const Folder repo = fixture("rules/mixed");
  said(repo.path(), {"config", "user.name", "Pickygit"});
  said(repo.path(), {"config", "user.email", "pickygit@example.com"});
  Session session = opened(repo.path());
  const std::size_t commits = session.saved().plan.commits.size();
  const std::string from = head_of(repo.path());
  const std::string tree = change_in(repo.path()).tree;
  applied(session);
  CHECK(said(repo.path(), {"rev-parse", "HEAD^{tree}"}) == tree);
  CHECK(said(repo.path(), {"rev-list", "--count", from + "..HEAD"}) == std::to_string(commits));
  CHECK(change_in(repo.path()).tree == tree);
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("the first commits of a repo are written on its branch, and no backup is kept") {
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  write_file(repo.path() + "/b.txt", "b\n");
  Session session = opened(repo.path());
  const std::size_t commits = session.saved().plan.commits.size();
  CHECK(apply(session, prepared(session)) == "");
  CHECK(said(repo.path(), {"rev-list", "--count", "main"}) == std::to_string(commits));
  CHECK(said(repo.path(), {"for-each-ref", "--format=%(refname)"}) == "refs/heads/main");
  CHECK(said(repo.path(), {"ls-tree", "--name-only", "main"}) == "a.txt\nb.txt");
  CHECK(status_of(repo.path()).empty());
  CHECK(session.changes().files.empty());
}

TEST_CASE("a detached head moves, and no branch does") {
  const Folder repo = own_change();
  const std::string from = head_of(repo.path());
  said(repo.path(), {"branch", "other"});
  Session session = opened(repo.path());
  applied(session);
  CHECK(run_git(repo.path(), {"symbolic-ref", "-q", "HEAD"}).status == 1);
  CHECK(said(repo.path(), {"rev-parse", "HEAD~6", "other"}) == from + "\n" + from);
  CHECK(status_of(repo.path()).empty());
}

TEST_CASE("an apply in a linked worktree moves that worktree's branch only") {
  const Folder repo = own_change();
  const Folder linked = temp_folder();
  said(repo.path(), {"worktree", "add", "-q", "-b", "linked", linked.path(), "ORIG_HEAD"});
  said(linked.path(), {"reset", "-q", "HEAD~1"});
  const std::string head = head_of(repo.path());
  const std::string status = status_of(repo.path());
  const std::string tree = change_in(linked.path()).tree;
  Session session = opened(linked.path());
  applied(session);
  CHECK(said(linked.path(), {"rev-parse", "linked^{tree}"}) == tree);
  CHECK(status_of(linked.path()).empty());
  CHECK(head_of(repo.path()) == head);
  CHECK(status_of(repo.path()) == status);
  CHECK(!path_exists(repo.path() + "/.git/pickygit"));
}

TEST_CASE("an apply that git can't sign says why and writes nothing") {
  const Folder repo = own_change();
  said(repo.path(), {"config", "commit.gpgSign", "yes"});
  said(repo.path(), {"config", "gpg.format", "ssh"});
  said(repo.path(), {"config", "user.signingkey", ".git/no-key"});
  const std::string head = head_of(repo.path());
  Session session = opened(repo.path());
  const std::string why = usage_error(apply(session, prepared(session)));
  CHECK(why.starts_with("git commit-tree failed: "));
  CHECK(why.contains("no-key"));
  CHECK(head_of(repo.path()) == head);
}

TEST_CASE("each commit is signed when git signs commits") {
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  write_file(repo.path() + "/b.txt", "b\n");
  said(repo.path(), {"-c", "alias.key=!ssh-keygen -q -t ed25519 -N '' -f .git/key", "key"});
  write_file(repo.path() + "/.git/signers",
             "pickygit@example.com " + file_text(repo.path() + "/.git/key.pub"));
  said(repo.path(), {"config", "commit.gpgSign", "yes"});
  said(repo.path(), {"config", "gpg.format", "ssh"});
  said(repo.path(), {"config", "user.signingkey", ".git/key"});
  said(repo.path(), {"config", "gpg.ssh.allowedSignersFile", ".git/signers"});
  Session session = opened(repo.path());
  const Preparation preparation = prepared(session);
  CHECK(preparation.progress().signs);
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  CHECK((std::signal(SIGINT, SIG_DFL) == SIG_DFL));
  CHECK(said(repo.path(), {"log", "--format=%G?", "main"}) == "G\nG");
}
}
