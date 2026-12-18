#include <doctest/doctest.h>

#include <ApprovalTests.hpp>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
namespace {
struct Run {
  std::string name{};
  std::string fixture{};
  std::vector<std::vector<std::string>> git{};
  std::string folder{"."};
};

std::vector<Run> runs() {
  std::vector<Run> table{
      {.name = "typescript", .fixture = "lang/typescript"},
      {.name = "cpp", .fixture = "lang/cpp"},
      {.name = "rust", .fixture = "lang/rust"},
      {.name = "python", .fixture = "lang/python"},
      {.name = "go", .fixture = "lang/go"},
      {.name = "mixed", .fixture = "rules/mixed"},
      {.name = "clean", .fixture = "states/clean"},
      {.name = "unborn", .fixture = "states/unborn"},
      {.name = "detached", .fixture = "states/basic", .git = {{"checkout", "-q", "--detach"}}},
      {.name = "subfolder", .fixture = "states/basic", .folder = "sub"},
      {.name = "worktree",
       .fixture = "states/basic",
       .git = {{"worktree", "add", "-q", "-b", "linked", "linked", "ORIG_HEAD"},
               {"-C", "linked", "reset", "-q", "HEAD~1"}},
       .folder = "linked"},
      {.name = "utf8",
       .fixture = "states/basic",
       .git = {{"checkout", "-q", "-b", "caf\xC3\xA9"}}}};
  if (holds_non_utf8_names()) {
    table.push_back({.name = "branch",
                     .fixture = "states/basic",
                     .git = {{"checkout", "-q", "-b", std::string("caf\xFF") + "e"}}});
  }
  return table;
}
}

TEST_CASE("plan json") {
  const ApprovalTests::Options json =
      ApprovalTests::Options().fileOptions().withFileExtension(".json").withNamer(
          ApprovalTests::TemplatedCustomNamer::create(
              "tests/bin/plan_test.{TestCaseName}.{ApprovedOrReceived}.{FileExtension}"));
  for (const Run& run : runs()) {
    CAPTURE(run.name);
    const Folder repo = fixture(run.fixture);
    for (const std::vector<std::string>& args : run.git) {
      CHECK(run_git(repo.path(), args).status == 0);
    }
    const Ran ran = run_program({programs().pickygit}, repo.path() + "/" + run.folder);
    CHECK(ran.status == 0);
    CHECK(ran.err == "");
    CHECK(ran.out.ends_with("}\n"));
    const auto section = ApprovalTests::NamerFactory::appendToOutputFilename(run.name);
    CHECK_NOTHROW(ApprovalTests::Approvals::verify(ran.out.substr(0, ran.out.size() - 1), json));
  }
}
}
