#include <doctest/doctest.h>

#include <ApprovalTests.hpp>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/apply/record.hpp"
#include "fixture.hpp"
#include "git/git.hpp"
#include "programs.hpp"
#include "runs.hpp"

namespace pickygit {
namespace {
ApprovalTests::Options approved_json() {
  return ApprovalTests::Options().fileOptions().withFileExtension(".json").withNamer(
      ApprovalTests::TemplatedCustomNamer::create(
          "tests/bin/saved_test.{TestCaseName}.{ApprovedOrReceived}.{FileExtension}"));
}

std::string plan_path(const Folder& repo) { return repo.path() + "/.git/pickygit/plan.json"; }

void write_start(const Folder& repo, const nlohmann::ordered_json& start) {
  write_file(repo.path() + "/.git/pickygit/ops.jsonl", start.dump() + "\n");
}

nlohmann::ordered_json saved_after(const Ran& ran, const Folder& repo,
                                   const std::set<std::string>& expected) {
  CHECK(ran.status == 0);
  CHECK(ran.err == "");
  const nlohmann::ordered_json saved =
      nlohmann::ordered_json::parse(file_text(plan_path(repo)), nullptr, false);
  std::set<std::string> ids;
  for (const nlohmann::ordered_json& commit : saved.at("commits")) {
    for (const nlohmann::ordered_json& id : commit.at("hunks")) {
      ids.insert(id.get<std::string>());
    }
  }
  CHECK(ids == expected);
  return saved;
}

nlohmann::ordered_json fresh_plan(const Folder& repo, const std::set<std::string>& expected) {
  return saved_after(run_program({programs().pickygit}, repo.path()), repo, expected);
}

std::set<std::string> change_ids() {
  return {".github/workflows/test.yml:47",
          ".golangci.yml:12",
          ".golangci.yml:30",
          "command_test.go:2926",
          "completions.go:375",
          "completions.go:773",
          "completions_test.go:1297",
          "completions_test.go:2899",
          "completions_test.go:2913",
          "completions_test.go:2927",
          "completions_test.go:2967",
          "doc/man_docs.go:212",
          "doc/man_docs.go:240",
          "doc/md_docs.go:69",
          "doc/md_docs.go:87",
          "doc/md_docs.go:105",
          "doc/rest_docs.go:82",
          "doc/rest_docs.go:101",
          "doc/rest_docs.go:118",
          "doc/yaml_docs.go:153"};
}

std::string file_of(std::string_view path, std::string_view text) {
  return "M 100644 inline " + std::string(path) + "\ndata " + std::to_string(text.size()) + "\n" +
         std::string(text) + "\n";
}

std::string commit_of(std::string_view message) {
  return "commit refs/heads/main\ncommitter Pickygit <pickygit@example.com> 1700000000 +0000\n"
         "data " +
         std::to_string(message.size()) + "\n" + std::string(message) + "\n";
}

Folder names_fixture() {
  return fixture_from(commit_of("base") + file_of("a.ts", "export const a = 1;\n") +
                      file_of("c.ts", "import { d } from \"./d\";\nexport const c = d;\n") +
                      file_of("d.ts", "export const d = 1;\n") + commit_of("change") +
                      file_of("a.ts", "import { b } from \"./b\";\nexport const a = b;\n") +
                      file_of("b.ts", "export const b = 1;\n") +
                      file_of("c.ts", "import { far } from \"./d\";\nexport const c = far;\n") +
                      file_of("d.ts", "export const far = 2;\n"));
}

nlohmann::ordered_json rearranged(nlohmann::ordered_json saved) {
  saved["version"] = 7U;
  saved["commits"] = nlohmann::ordered_json::array(
      {nlohmann::ordered_json::object(
           {{"hunks",
             nlohmann::ordered_json::array({".github/workflows/test.yml:47", ".golangci.yml:12",
                                            ".golangci.yml:30", "command_test.go:2926"})},
            {"title", "Fix the first rows"}}),
       nlohmann::ordered_json::object(
           {{"hunks", nlohmann::ordered_json::array(
                          {"completions.go:375", "completions.go:773", "completions_test.go:1297",
                           "completions_test.go:2899", "completions_test.go:2913",
                           "completions_test.go:2927", "completions_test.go:2967",
                           "doc/man_docs.go:212", "doc/man_docs.go:240"})}})});
  saved["unplaced"] = nlohmann::ordered_json::array(
      {"doc/md_docs.go:69", "doc/md_docs.go:87", "doc/md_docs.go:105"});
  saved["left_out"] =
      nlohmann::ordered_json::array({"doc/rest_docs.go:82", "doc/rest_docs.go:101",
                                     "doc/rest_docs.go:118", "doc/yaml_docs.go:153"});
  return saved;
}
}

TEST_CASE("saved plan") {
  const Folder repo = cobra_change();
  write_start(repo, rearranged(fresh_plan(repo, change_ids())));
  const Ran ran = run_program({programs().pickygit}, repo.path());
  CHECK(ran.status == 1);
  CHECK(ran.err == "");
  CHECK(ran.out.ends_with("}\n"));
  CHECK_NOTHROW(
      ApprovalTests::Approvals::verify(ran.out.substr(0, ran.out.size() - 1), approved_json()));
}

TEST_CASE(
    "show prints the plan, a step with problems exits 0, and a refusal is one line on stderr") {
  const Folder repo = cobra_change();
  write_start(repo, rearranged(fresh_plan(repo, change_ids())));
  const Ran plan = pickygit_in(repo.path());
  CHECK(plan.status == 1);
  CHECK(pickygit_in(repo.path(), {"note", "2", "ask first"}) ==
        Ran{2, "", "pickygit: the plan is not the one last shown; run `pickygit show` first\n"});
  CHECK(pickygit_in(repo.path(), {"show"}) == plan);
  const nlohmann::json problems = nlohmann::json::parse(plan.out, nullptr, false)["problems"];
  CHECK(problems.size() == 3);
  const Ran noted = pickygit_in(repo.path(), {"note", "2", "ask first"});
  CHECK(noted.status == 0);
  CHECK(noted.err == "");
  CHECK(nlohmann::json::parse(noted.out, nullptr, false) ==
        nlohmann::json{{"schema", 2},
                       {"plan", 8},
                       {"n", 2},
                       {"problems", problems},
                       {"warnings", nlohmann::json::array()}});
  const Ran shown = pickygit_in(repo.path(), {"show", "2"});
  CHECK(shown.status == 0);
  CHECK(shown.err == "");
  const nlohmann::json second = nlohmann::json::parse(shown.out, nullptr, false);
  CHECK(second["note"] == "ask first");
  CHECK(second["problems"] == nlohmann::json::array());
  CHECK(pickygit_in(repo.path(), {"msg", "1", "fix: mine"}) ==
        Ran{2, "", "pickygit: a person wrote the title of commit 1, so it stays\n"});
}

TEST_CASE("the commands take a folder, a file and words that are not ascii") {
  const Folder folder = temp_folder();
  const Folder change = cobra_change();
  const std::string repo = folder.path() + "/caf\xC3\xA9 and tea";
  const std::string hunk = "na\xC3\xAFve.txt:0";
  move_file(change.path(), repo);
  write_file(repo + "/na\xC3\xAFve.txt", "one\n");
  const auto answer = [&repo](const std::vector<std::string>& words) {
    const Ran ran = pickygit_in(repo, words);
    CHECK(ran.status == 0);
    CHECK(ran.err == "");
    return nlohmann::json::parse(ran.out, nullptr, false);
  };
  CHECK(answer({"show"})["schema"] == 2);
  CHECK(answer({"move", hunk, "--to", "1"})["moved"] == nlohmann::json::array({hunk}));
  CHECK(answer({"show"})["schema"] == 2);
  CHECK(answer({"msg", "1", "docs: na\xC3\xAFve"})["n"] == 1);
  const nlohmann::json shown = answer({"show", "1"});
  CHECK(shown["title"] == "docs: na\xC3\xAFve");
  CHECK(shown["hunks"].back() ==
        nlohmann::json{{"id", hunk}, {"removed", 0}, {"added", 1}, {"text", "+one"}});
}

TEST_CASE("stale plan") {
  const Folder repo = cobra_change();
  const Ran first = run_program({programs().pickygit}, repo.path());
  const nlohmann::ordered_json fresh = saved_after(first, repo, change_ids());
  CHECK(first.out.ends_with("}\n"));
  CHECK_NOTHROW(
      ApprovalTests::Approvals::verify(first.out.substr(0, first.out.size() - 1), approved_json()));
  for (const std::string key : {"base", "tree"}) {
    CAPTURE(key);
    nlohmann::ordered_json stale = rearranged(fresh);
    stale[key] = std::string(40, '0');
    write_start(repo, stale);
    CHECK(run_program({programs().pickygit}, repo.path()) == first);
    CHECK(nlohmann::ordered_json::parse(file_text(plan_path(repo)), nullptr, false) == fresh);
  }
}

TEST_CASE("a start that finishes a broken-off apply says so on stderr and prints the new plan") {
  const Folder repo = cobra_change();
  const Ran planned = run_program({programs().pickygit}, repo.path());
  const std::string index = one_line(run_git(repo.path(), {"write-tree"}).out);
  const std::string tree = saved_after(planned, repo, change_ids()).at("tree").get<std::string>();
  const std::string tip =
      one_line(run_git(repo.path(), {"commit-tree", "-p", "HEAD", "-m", "all", tree}).out);
  const std::string log = repo.path() + "/.git/pickygit/ops.jsonl";
  write_file(log, file_text(log) + applied_line({.tip = tip, .index = index}));
  CHECK(run_git(repo.path(), {"update-ref", "--no-deref", "HEAD", tip}).status == 0);
  const Ran ran = run_program({programs().pickygit}, repo.path());
  CHECK(ran.status == 0);
  CHECK(ran.err == "pickygit: finished an apply that was broken off; your files are untouched\n");
  CHECK(run_program({programs().pickygit}, repo.path()) == Ran{0, ran.out, ""});
}

TEST_CASE("plan with problems") {
  const Folder repo = names_fixture();
  nlohmann::ordered_json saved = fresh_plan(repo, {"a.ts:1", "b.ts:0", "c.ts:1", "d.ts:1"});
  saved["commits"] = nlohmann::ordered_json::array(
      {nlohmann::ordered_json::object(
           {{"hunks", nlohmann::ordered_json::array({"a.ts:1", "c.ts:1"})}}),
       nlohmann::ordered_json::object({{"hunks", nlohmann::ordered_json::array({"d.ts:1"})}})});
  saved["unplaced"] = nlohmann::ordered_json::array();
  saved["left_out"] = nlohmann::ordered_json::array({"b.ts:0"});
  write_start(repo, saved);
  const Ran ran = run_program({programs().pickygit}, repo.path());
  CHECK(ran.status == 1);
  CHECK(ran.err == "");
  CHECK(ran.out.ends_with("}\n"));
  CHECK_NOTHROW(
      ApprovalTests::Approvals::verify(ran.out.substr(0, ran.out.size() - 1), approved_json()));
  const nlohmann::json all = nlohmann::json::parse(ran.out, nullptr, false)["problems"];
  const Ran first = pickygit_in(repo.path(), {"show", "1"});
  CHECK(first.status == 0);
  CHECK(nlohmann::json::parse(first.out, nullptr, false)["problems"] == all);
}
}
