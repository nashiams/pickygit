#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "apply/prepared.hpp"
#include "built.hpp"
#include "check/shell.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "session/sessions.hpp"

namespace pickygit {
TEST_CASE("the command runs on the files of each commit, which are then the commits written") {
  const Built repo;
  repo.command("git rev-parse 'HEAD^{tree}' >> '" + repo.note() + "'; git status --porcelain >> '" +
               repo.note() + "'");
  Session session = repo.three_commits();
  const std::string from = head_of(repo.path());
  const std::string refs = said(repo.path(), {"log", "--all", "--format=%H"});
  const Preparation preparation = prepared(session);
  CHECK(preparation.progress().problems.empty());
  CHECK(preparation.progress().done == 3);
  CHECK(said(repo.path(), {"log", "--all", "--format=%H"}) == refs);
  CHECK(message_of(apply(session, preparation)) == "(no error)");
  CHECK(said(repo.path(), {"log", "--reverse", "--format=%T", from + "..HEAD"}) + "\n" ==
        repo.noted());
}

TEST_CASE(
    "a build that fails in the middle is that commit's problem, and the later ones are built") {
  const Built repo;
  repo.command("echo x >> '" + repo.note() +
               "'; if grep -q more b.txt && ! grep -q more c.txt; then echo broken; exit 9; fi");
  Session session = repo.three_commits();
  const Preparation preparation = prepared(session);
  REQUIRE(failed_builds(preparation.progress()) == std::vector<std::size_t>{1});
  CHECK(preparation.progress().problems[0].lines == std::vector<std::string>{"broken"});
  CHECK(preparation.progress().problems[0].log.ends_with("/.git/pickygit/apply/logs/build-2.log"));
  CHECK(repo.noted() == "x\nx\nx\n");
  const Result<std::string> result = apply(session, preparation);
  REQUIRE(!result);
  CHECK(result.error().exit == Exit::problems);
}

TEST_CASE("a build that passed is not run again for the same files and command; a failed one is") {
  const Built repo;
  const std::string command =
      "echo x >> '" + repo.note() + "'; grep -q more c.txt || ! grep -q more b.txt";
  repo.command(command);
  const Session session = repo.three_commits();
  CHECK(failed_builds(prepared(session).progress()) == std::vector<std::size_t>{1});
  CHECK(repo.noted() == "x\nx\nx\n");
  const Progress again = prepared(session).progress();
  CHECK(failed_builds(again) == std::vector<std::size_t>{1});
  CHECK(again.done == 3);
  CHECK(repo.noted() == "x\nx\nx\nx\n");
  repo.command(command + " ");
  CHECK(failed_builds(prepared(session).progress()) == std::vector<std::size_t>{1});
  CHECK(repo.noted() == "x\nx\nx\nx\nx\nx\nx\n");
}

TEST_CASE("a preparation goes through its stages and counts each from none") {
  const Built repo;
  repo.command("true");
  const Session session = repo.three_commits();
  const std::string old = repo.path() + "/.git/pickygit/apply/logs/old.log";
  for (const bool cached : {false, true}) {
    CAPTURE(cached);
    Preparation preparation(session);
    std::vector<std::pair<Stage, std::size_t>> seen{{Stage::titles, 0}};
    for ([[maybe_unused]] const int turn : std::views::iota(0, 4000)) {
      const Stage before = preparation.progress().stage;
      if (before == Stage::ready) {
        break;
      }
      CHECK(message_of(preparation.work()) == "(no error)");
      if (preparation.progress().stage != before) {
        seen.emplace_back(preparation.progress().stage, preparation.progress().done);
      }
    }
    CHECK((seen ==
           std::vector<std::pair<Stage, std::size_t>>{
               {Stage::titles, 0}, {Stage::trees, 0}, {Stage::builds, 0}, {Stage::ready, 3}}));
    const auto began = std::chrono::steady_clock::now();
    for ([[maybe_unused]] const int turn : std::views::iota(0, 40)) {
      CHECK(message_of(preparation.work()) == "(no error)");
    }
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(1000));
    CHECK(!path_exists(old));
    write_file(old, "");
  }
}

TEST_CASE("a build that leaves git's lock in its folder stops this preparation, not the next") {
  const Built repo;
  repo.command("echo x > \"$(git rev-parse --git-path index.lock)\"");
  const Session session = repo.three_commits();
  {
    Preparation preparation(session);
    CHECK(usage_error(worked(preparation)).starts_with("cannot build the commits: "));
    CHECK(message_of(worked(preparation)) == "(no error)");
    CHECK(preparation.progress().stage == Stage::builds);
  }
  CHECK(path_exists(repo.marker()));
  repo.command("true");
  CHECK(prepared(session).progress().problems.empty());
  CHECK(!path_exists(repo.marker()));
}

TEST_CASE("a commit whose files can't be written stops the preparation with git's last word") {
  const Built repo;
  write_file(repo.path() + "/.git/info/attributes", "b.txt filter=broken\n");
  said(repo.path(), {"config", "filter.broken.required", "true"});
  said(repo.path(), {"config", "filter.broken.clean", "cat"});
  said(repo.path(), {"config", "filter.broken.smudge", "echo one >&2; exit 1"});
  repo.command("true");
  Preparation preparation(repo.three_commits());
  CHECK(usage_error(worked(preparation)) ==
        "cannot build the commits: fatal: b.txt: smudge filter broken failed");
}

TEST_CASE("a command can't reach into the script that runs it") {
  const Built repo;
  repo.command("exit 3\n)\nexit 0\n(\n:");
  const Preparation preparation = prepared(repo.three_commits());
  REQUIRE(failed_builds(preparation.progress()).size() == 3);
  CHECK(preparation.progress().problems[0].lines == std::vector<std::string>{"exit 3"});
}

TEST_CASE("a pass that was only half written does not count") {
  const Built repo;
  const std::string command = "echo x >> '" + repo.note() + "'";
  repo.command(command);
  const Session session = repo.three_commits();
  static_cast<void>(prepared(session));
  const std::string checks = repo.path() + "/.git/pickygit/checks/";
  const std::vector<std::string> trees = names_in(checks);
  REQUIRE(trees.size() == 3);
  write_file(checks + trees[0], command);
  write_file(checks + trees[1], "");
  static_cast<void>(prepared(session));
  CHECK(repo.noted() == "x\nx\nx\nx\nx\n");
}

TEST_CASE("a build that hangs is stopped with the preparation, and its leftovers are cleaned") {
  const Built repo;
  repo.command("if [ -f left ]; then echo dirty; exit 1; fi; if [ ! -f '" + repo.note() +
               "' ]; then echo x > left; echo x > '" + repo.note() + "'; sleep 100; fi");
  const Session session = repo.three_commits();
  const std::string refs = said(repo.path(), {"log", "--all", "--format=%H"});
  {
    Preparation preparation(session);
    CHECK(soon([&] {
      CHECK(message_of(preparation.work()) == "(no error)");
      return path_exists(repo.note());
    }));
    CHECK(preparation.progress().stage == Stage::builds);
    CHECK(preparation.progress().done == 0);
  }
  CHECK(path_exists(repo.marker()));
  const std::string parked = repo.path() + "/.git/pickygit/apply/logs/park.log";
  CHECK(path_exists(parked));
  CHECK(said(repo.path(), {"log", "--all", "--format=%H"}) == refs);
  {
    const Preparation preparation = prepared(session);
    CHECK(preparation.progress().problems.empty());
    remove_file(parked);
  }
  CHECK(!path_exists(parked));
  CHECK(!path_exists(repo.marker()));
}

TEST_CASE("a preparation stopped while the folder moves leaves nothing for the next one's builds") {
  const Built built;
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  committed(repo.path(), "base");
  for (const std::string name : {"/a.txt", "/m.txt", "/z.txt"}) {
    write_file(repo.path() + name, "more\n");
  }
  write_file(repo.path() + "/.git/info/attributes", "z.txt filter=slow\n");
  said(repo.path(), {"config", "filter.slow.smudge", "echo x > '" + built.note() + "'; sleep 100"});
  said(repo.path(), {"config", "pickygit.check", "true"});
  const std::vector<Piece> added{Piece{.slot = 1}, Piece{.slot = 2}};
  Session session = opened(repo.path());
  took(session, Edit{Move{.pieces = added, .to = in(0)}});
  took(session, Edit{MoveToNew{.pieces = added, .below = 1}});
  {
    Preparation preparation(session);
    CHECK(soon([&] {
      CHECK(message_of(preparation.work()) == "(no error)");
      return path_exists(built.note());
    }));
    CHECK(preparation.progress().done == 1);
  }
  said(repo.path(), {"config", "--unset", "filter.slow.smudge"});
  said(repo.path(), {"config", "pickygit.check", "[ -f z.txt ] || [ ! -f m.txt ]"});
  CHECK(prepared(session).progress().problems.empty());
}

TEST_CASE("who builds is told that submodules are empty") {
  const Built repo;
  const std::string warning = "submodules stay empty, so a build that needs them fails";
  const auto warned = [&repo, &warning] {
    return std::ranges::count(prepared(opened(repo.path())).progress().warnings, warning);
  };
  repo.command("true");
  CHECK(warned() == 0);
  write_file(repo.path() + "/.gitmodules", "[submodule \"x\"]\n\tpath = x\n\turl = ../x\n");
  CHECK(warned() == 1);
  said(repo.path(), {"config", "--unset", "pickygit.check"});
  CHECK(warned() == 0);
}

TEST_CASE("what a finished build leaves behind is kept for the next commit's build") {
  const Built repo;
  repo.command("[ ! -f left ] || echo x >> '" + repo.note() + "'; echo x > left");
  static_cast<void>(prepared(repo.three_commits()));
  CHECK(repo.noted() == "x\nx\n");
}

TEST_CASE("a build that fails in the shell shows the shell's reason and not pickygit's script") {
  const Built repo;
  repo.command(
      "echo \"[$PICKYGIT_BUILD$PICKYGIT_CHECK$GIT_CONFIG_PARAMETERS]\"\n"
      "read answer < /no/such/file\nno-such-program # note");
  const Preparation preparation = prepared(repo.three_commits());
  REQUIRE(failed_builds(preparation.progress()).size() == 3);
  for (const Refusal& refusal : preparation.progress().problems) {
    REQUIRE(refusal.lines.size() == 3);
    CHECK(refusal.lines[0] == "[]");
    CHECK(refusal.lines[1].contains("/no/such/file"));
    CHECK(refusal.lines[2].starts_with("sh: "));
    CHECK(refusal.lines[2].contains(": no-such-program: "));
    CHECK(!file_text(refusal.log).contains("PICKYGIT"));
  }
}

TEST_CASE("a build that ended early without a word was killed" * doctest::skip(!posix())) {
  const Built repo;
  const Folder early = temp_folder();
  make_script(early.path() + "/git",
              "#!/bin/sh\ncase \" $* \" in *\" pickygit-build \"*) exit 0 ;; esac\nexec '" +
                  git_in(early.path()).program + "' \"$@\"\n");
  const Variables path({{"PATH", joined({early.path(), environment("PATH").value_or("")})}});
  repo.command("true");
  const Preparation preparation = prepared(repo.three_commits());
  REQUIRE(failed_builds(preparation.progress()).size() == 3);
  CHECK(preparation.progress().problems[0].lines == std::vector<std::string>{"killed"});
}

TEST_CASE("files changed while the builds run stop the apply") {
  const Built repo;
  repo.command("echo x >> '" + repo.path() + "/a.txt'");
  Preparation preparation(repo.three_commits());
  const Result<void> result = worked(preparation);
  REQUIRE(!result);
  CHECK(result.error().exit == Exit::repo_changed);
}

TEST_CASE("a build runs in its own folder when git's variables name another one around it") {
  const Folder home = temp_folder();
  const Folder hidden = temp_folder();
  const Folder other = empty_repo();
  const std::string top = said(other.path(), {"rev-parse", "--show-toplevel"});
  const std::string cache = home.path() + "/.cache";
  const Variables dotfiles({{"GIT_DIR", hidden.path()},
                            {"GIT_WORK_TREE", home.path()},
                            {"XDG_CACHE_HOME", cache},
                            {"LOCALAPPDATA", cache}});
  said(home.path(), {"init", "-q", "-b", "main"});
  said(home.path(), {"config", "core.autocrlf", "false"});
  said(home.path(), {"config", "user.name", "Pickygit"});
  said(home.path(), {"config", "user.email", "pickygit@example.com"});
  write_file(hidden.path() + "/info/exclude", ".cache/\n");
  write_file(cache + "/here", "");
  write_file(home.path() + "/a.txt", "a\n");
  committed(home.path(), "base");
  write_file(home.path() + "/a.txt", "a\nmore\n");
  write_file(home.path() + "/b.txt", "b\n");
  said(home.path(), {"config", "pickygit.check",
                     "echo x > made; test ! -e .cache && test \"$(git -C '" + other.path() +
                         "' rev-parse --show-toplevel)\" = '" + top + "'"});
  CHECK(prepared(opened(home.path())).progress().problems.empty());
  CHECK(!path_exists(home.path() + "/made"));
}

TEST_CASE("without a cache folder nothing can be built") {
  const Built repo;
  repo.command("exit 0");
  const Session session = repo.three_commits();
  const std::vector<std::optional<std::string>> places{std::nullopt, "relative"};
  for (const std::optional<std::string>& place : places) {
    const Variables none({{"XDG_CACHE_HOME", place}, {"HOME", place}, {"LOCALAPPDATA", place}});
    Preparation preparation(session);
    CHECK(usage_error(worked(preparation)).starts_with("no cache folder: set "));
  }
}
}
