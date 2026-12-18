#include <doctest/doctest.h>

#include <ApprovalTests.hpp>
#include <string>

#include "fixture.hpp"
#include "programs.hpp"
#include "runs.hpp"

namespace pickygit {
TEST_CASE("plan json") {
  const ApprovalTests::Options json =
      ApprovalTests::Options().fileOptions().withFileExtension(".json").withNamer(
          ApprovalTests::TemplatedCustomNamer::create(
              "tests/bin/plan_test.{TestCaseName}.{ApprovedOrReceived}.{FileExtension}"));
  for (const Run& run : runs()) {
    CAPTURE(run.name);
    const Folder repo = prepared(run);
    const Ran ran = run_program({programs().pickygit}, repo.path() + "/" + run.folder);
    CHECK(ran.status == 0);
    CHECK(ran.err == "");
    CHECK(ran.out.ends_with("}\n"));
    const auto section = ApprovalTests::NamerFactory::appendToOutputFilename(run.name);
    CHECK_NOTHROW(ApprovalTests::Approvals::verify(ran.out.substr(0, ran.out.size() - 1), json));
  }
}
}
