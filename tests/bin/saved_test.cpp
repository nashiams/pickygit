#include <doctest/doctest.h>

#include <ApprovalTests.hpp>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <string_view>

#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
namespace {
ApprovalTests::Options approved_json() {
  return ApprovalTests::Options().fileOptions().withFileExtension(".json").withNamer(
      ApprovalTests::TemplatedCustomNamer::create(
          "tests/bin/saved_test.{TestCaseName}.{ApprovedOrReceived}.{FileExtension}"));
}

std::string plan_path(const Folder& repo) { return repo.path() + "/.git/pickygit/plan.json"; }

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
  return {"a.txt:1",   "a.txt:12",     "algo.txt:1", "caf\xC3\xA9.txt:1",
          "dos.txt:7", "indent.txt:1", "new.txt:0",  "uno.txt:7"};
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

Folder imports_fixture() {
  return fixture_from(commit_of("base") + file_of("a.ts", "export const a = 1;\n") +
                      file_of("c.ts", "import { d } from \"./d\";\nexport const c = d;\n") +
                      file_of("d.ts", "export const d = 1;\n") + commit_of("change") +
                      file_of("a.ts", "import { b } from \"./b\";\nexport const a = b;\n") +
                      file_of("b.ts", "export const b = 1;\n") +
                      file_of("c.ts", "import { d } from \"./d\";\nexport const c = d + 1;\n") +
                      file_of("d.ts", "export const d = 2;\n"));
}

nlohmann::ordered_json rearranged(nlohmann::ordered_json saved) {
  saved["version"] = 7U;
  saved["commits"] = nlohmann::ordered_json::array(
      {nlohmann::ordered_json::object(
           {{"hunks", nlohmann::ordered_json::array({"a.txt:1", "algo.txt:1", "dos.txt:7"})},
            {"title", "Fix the first rows"}}),
       nlohmann::ordered_json::object(
           {{"hunks", nlohmann::ordered_json::array({"a.txt:12", "indent.txt:1", "uno.txt:7"})}})});
  saved["unplaced"] = nlohmann::ordered_json::array({"caf\xC3\xA9.txt:1"});
  saved["left_out"] = nlohmann::ordered_json::array({"new.txt:0"});
  return saved;
}
}

TEST_CASE("saved plan") {
  const Folder repo = fixture("states/change");
  write_file(plan_path(repo), rearranged(fresh_plan(repo, change_ids())).dump());
  const Ran ran = run_program({programs().pickygit}, repo.path());
  CHECK(ran.status == 1);
  CHECK(ran.err == "");
  CHECK(ran.out.ends_with("}\n"));
  CHECK_NOTHROW(
      ApprovalTests::Approvals::verify(ran.out.substr(0, ran.out.size() - 1), approved_json()));
}

TEST_CASE("stale plan") {
  const Folder repo = fixture("states/change");
  const Ran first = run_program({programs().pickygit}, repo.path());
  const nlohmann::ordered_json fresh = saved_after(first, repo, change_ids());
  CHECK(first.out.ends_with("}\n"));
  CHECK_NOTHROW(
      ApprovalTests::Approvals::verify(first.out.substr(0, first.out.size() - 1), approved_json()));
  for (const std::string key : {"base", "tree"}) {
    CAPTURE(key);
    nlohmann::ordered_json stale = rearranged(fresh);
    stale[key] = std::string(40, '0');
    write_file(plan_path(repo), stale.dump());
    CHECK(run_program({programs().pickygit}, repo.path()) == first);
    CHECK(nlohmann::ordered_json::parse(file_text(plan_path(repo)), nullptr, false) == fresh);
  }
}

TEST_CASE("plan with problems") {
  const Folder repo = imports_fixture();
  nlohmann::ordered_json saved = fresh_plan(repo, {"a.ts:1", "b.ts:0", "c.ts:1", "d.ts:1"});
  saved["commits"] = nlohmann::ordered_json::array(
      {nlohmann::ordered_json::object(
           {{"hunks", nlohmann::ordered_json::array({"a.ts:1", "c.ts:1"})}}),
       nlohmann::ordered_json::object({{"hunks", nlohmann::ordered_json::array({"d.ts:1"})}})});
  saved["unplaced"] = nlohmann::ordered_json::array();
  saved["left_out"] = nlohmann::ordered_json::array({"b.ts:0"});
  write_file(plan_path(repo), saved.dump());
  const Ran ran = run_program({programs().pickygit}, repo.path());
  CHECK(ran.status == 1);
  CHECK(ran.err == "");
  CHECK(ran.out.ends_with("}\n"));
  CHECK_NOTHROW(
      ApprovalTests::Approvals::verify(ran.out.substr(0, ran.out.size() - 1), approved_json()));
}
}
