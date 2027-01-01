#include <doctest/doctest.h>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "corpus.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "programs.hpp"
#include "runs.hpp"

namespace pickygit {
namespace {
struct Answer {
  int writes{};
  std::string matches{"true"};
  std::string problems{"[]"};
  std::string check{"null"};
};

std::string line_of(const Answer& answer) {
  return R"({"schema":2,"dry_run":true,"writes":)" + std::to_string(answer.writes) +
         R"(,"tree_matches":)" + answer.matches + R"(,"problems":)" + answer.problems +
         R"(,"warnings":[],"check":)" + answer.check +
         R"(,"next":"a person applies it from the terminal UI"})" + "\n";
}

Ran apply_in(const std::string& folder) {
  return run_program({programs().pickygit, "apply"}, folder);
}

std::string built(const std::string& command, int passed, int failed) {
  return R"({"cmd":")" + command + R"(","passed":)" + std::to_string(passed) + R"(,"failed":)" +
         std::to_string(failed) + "}";
}

Ran without_logs(Ran answer, const std::vector<std::string>& logged) {
  nlohmann::ordered_json json = nlohmann::ordered_json::parse(answer.out, nullptr, false);
  REQUIRE(json.is_object());
  std::vector<std::string> found{};
  for (nlohmann::ordered_json& problem : json.at("problems")) {
    found.push_back(file_text(problem.at("log").get<std::string>()));
    problem.erase("log");
  }
  CHECK(found == logged);
  answer.out = json.dump() + "\n";
  return answer;
}

Folder own_change() {
  Folder folder = cobra_change();
  said(folder.path(), {"config", "user.name", "Pickygit"});
  said(folder.path(), {"config", "user.email", "pickygit@example.com"});
  said(folder.path(), {"config", "commit.gpgSign", "false"});
  return folder;
}

void set_check(const std::string& repo, const std::string& command) {
  CHECK(run_git(repo, {"config", "pickygit.check", command}).status == 0);
}

Variables cache_in(const Folder& folder) {
  const std::string path = folder.path() + "/caf\xC3\xA9 cache";
  return Variables({{"XDG_CACHE_HOME", path}, {"LOCALAPPDATA", path}});
}

std::vector<std::string> kept_in(const std::string& repo) {
  std::vector<std::string> kept{};
  for (const std::string file : {"index", "HEAD", "pickygit/plan.json", "pickygit/ops.jsonl"}) {
    kept.push_back(file_text(repo + "/.git/" + file));
  }
  const std::vector<std::vector<std::string>> asked{
      {"for-each-ref"},
      {"rev-parse", "HEAD"},
      {"--no-optional-locks", "status", "--porcelain", "--untracked-files=all"},
      {"--no-optional-locks", "diff", "HEAD"}};
  for (const std::vector<std::string>& args : asked) {
    kept.push_back(run_git(repo, args).out);
  }
  CHECK(std::ranges::none_of(kept, [](const std::string& part) { return part.empty(); }));
  return kept;
}
}

TEST_CASE("without a terminal, apply says what it would write and leaves the repo as it was") {
  const Folder folder = temp_folder();
  const Variables cache = cache_in(folder);
  const Folder change = own_change();
  const std::string repo = folder.path() + "/caf\xC3\xA9 and tea";
  move_file(change.path(), repo);
  CHECK(run_git(repo, {"checkout", "-q", "-b", "tea"}).status == 0);
  CHECK(run_program({programs().pickygit}, repo).status == 0);
  const std::vector<std::string> before = kept_in(repo);

  CHECK(apply_in(repo) == Ran{0, line_of({.writes = 5}), ""});
  CHECK(kept_in(repo) == before);

  const std::string passes = "test -f go.mod";
  set_check(repo, passes);
  CHECK(apply_in(repo) == Ran{0, line_of({.writes = 5, .check = built(passes, 5, 0)}), ""});
  CHECK(kept_in(repo) == before);

  const std::string fails =
      "! grep -q 'Deprecated) == 0' doc/yaml_docs.go || "
      "{ echo yaml_docs.go:; echo; echo does not build; exit 3; }";
  set_check(repo, fails);
  make_script(repo + "/.git/hooks/commit-msg",
              "#!/bin/sh\ngrep -qx 'Update completions' \"$1\" || exit 0\n"
              "echo 'say what changed' >&2\nexit 1\n");
  const std::string problems =
      R"([{"n":3,"kind":"hook","lines":["say what changed"]},)"
      R"({"n":5,"kind":"build","lines":["yaml_docs.go:","does not build"]}])";
  CHECK(without_logs(apply_in(repo), {"say what changed\n", "yaml_docs.go:\n\ndoes not build\n"}) ==
        Ran{1, line_of({.writes = 5, .problems = problems, .check = built(fails, 4, 1)}), ""});
  CHECK(kept_in(repo) == before);
}

TEST_CASE("a build the shell can't run gives the shell's reason and not pickygit's script") {
  const Folder folder = temp_folder();
  const Variables cache = cache_in(folder);
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  committed(repo.path(), "base");
  write_file(repo.path() + "/a.txt", "a\nmore\n");
  set_check(repo.path(), "cat < no-such-file");
  const Ran answer = apply_in(repo.path());
  CHECK(answer.status == 1);
  const nlohmann::ordered_json json = nlohmann::ordered_json::parse(answer.out, nullptr, false);
  REQUIRE(json.is_object());
  REQUIRE(json.at("problems").size() == 1);
  const nlohmann::ordered_json& lines = json.at("problems").at(0).at("lines");
  REQUIRE(lines.size() == 1);
  const std::string line = lines.at(0).get<std::string>();
  CHECK(line.contains("no-such-file"));
  CHECK(!line.contains("trap"));
  CHECK(!line.contains("PICKYGIT"));
}

TEST_CASE("apply runs nothing for a plan with problems or without commits, and lists why") {
  const Folder repo = cobra_change();
  CHECK(run_program({programs().pickygit}, repo.path()).status == 0);
  nlohmann::ordered_json saved = nlohmann::ordered_json::parse(
      file_text(repo.path() + "/.git/pickygit/plan.json"), nullptr, false);
  saved["unplaced"] = saved.at("commits").at(0).at("hunks");
  saved["commits"].erase(0);
  write_file(repo.path() + "/.git/pickygit/ops.jsonl", saved.dump() + "\n");
  CHECK(
      apply_in(repo.path()) ==
      Ran{1,
          line_of({.writes = 4,
                   .matches = "null",
                   .problems = R"([{"kind":"unplaced","hunk":".github/workflows/test.yml:47"}])"}),
          ""});
  const Folder clean = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(apply_in(clean.path()) ==
        Ran{1, line_of({.matches = "null", .problems = R"([{"kind":"no_commits"}])"}), ""});
}

TEST_CASE("apply exits 2 with git's reason when git has no name to commit with") {
  const Folder folder = temp_folder();
  const std::string empty = folder.path() + "/gitconfig";
  write_file(empty, "");
  const Folder repo = cobra_change();
  said(repo.path(), {"config", "user.useConfigOnly", "true"});
  const Variables nobody({{"GIT_CONFIG_GLOBAL", empty}, {"GIT_CONFIG_SYSTEM", empty}});
  const Ran answer = apply_in(repo.path());
  CHECK(answer.status == 2);
  CHECK(answer.out == "");
  CHECK(answer.err.starts_with("pickygit: git var failed: fatal: no "));
  CHECK(answer.err.ends_with(" was given and auto-detection is disabled\n"));
}

TEST_CASE("apply exits 3 when the files change while it runs") {
  const Folder repo = own_change();
  make_script(repo.path() + "/.git/hooks/commit-msg", "#!/bin/sh\necho more >> go.mod\n");
  CHECK(apply_in(repo.path()) ==
        Ran{3, "", "pickygit: the repo changed since the plan; run pickygit again\n"});
}

TEST_CASE("apply exits 4 when git gives the commits another tree, where a script can be git" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Folder repo = own_change();
  const std::string real = "'" + git_in(folder.path()).program + "' \"$@\"";
  make_script(folder.path() + "/git",
              "#!/bin/sh\ncase \" $* \" in *' fast-import '*)\n"
              "  LC_ALL=C sed 's/^M 100644 /M 100755 /' | " +
                  real + "\n  exit ;;\nesac\nexec " + real + "\n");
  const Variables path(
      {{"PATH", joined({folder.path(), environment("PATH").value_or(std::string())})}});
  CHECK(apply_in(repo.path()) ==
        Ran{4, "", "pickygit: the planned commits do not give your files\n"});
}

TEST_CASE("a build command, its output and a folder that aren't utf-8 are shown escaped" *
          doctest::skip(!holds_non_utf8_names())) {
  const Folder folder = temp_folder();
  const Variables cache = cache_in(folder);
  const Folder change = own_change();
  const std::string repo = folder.path() + "/caf\xFF";
  move_file(change.path(), repo);
  set_check(repo, "echo \xFF; test ! -f doc/yaml_docs.go");
  const Ran answer = apply_in(repo);
  CHECK(answer.status == 1);
  CHECK(answer.err == "");
  const nlohmann::ordered_json json = nlohmann::ordered_json::parse(answer.out, nullptr, false);
  REQUIRE(json.is_object());
  CHECK(json.at("check").dump() == built(R"(echo \\xFF; test ! -f doc/yaml_docs.go)", 0, 5));
  CHECK(json.at("problems").size() == 5);
  for (const nlohmann::ordered_json& problem : json.at("problems")) {
    CHECK(problem.at("lines").dump() == R"(["\\xFF"])");
    CHECK(problem.at("log").get<std::string>().find("/caf\\xFF/.git/") != std::string::npos);
  }
}
}
