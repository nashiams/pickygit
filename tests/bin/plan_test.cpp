#include <doctest/doctest.h>

#include <ApprovalTests.hpp>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"
#include "runs.hpp"

namespace pickygit {
namespace {
const Ran cannot_write{1, "", "pickygit: cannot write to stdout\n"};
}

TEST_CASE("--version exits 1 with one line on stderr when stdout is full" *
          doctest::skip(!path_exists("/dev/full"))) {
  const std::vector<std::string> version{programs().pickygit, "--version"};
  const Ran printed = run_program(version);
  CHECK(printed.status == 0);
  CHECK(printed.out != "");
  CHECK(run_program(version, ".", {}, Full::out) == cannot_write);
}

TEST_CASE("each run prints its approved plan json, and exits 1 with one line when stdout is full") {
  for (const Run& run : runs()) {
    CAPTURE(run.name);
    const Folder repo = prepared(run);
    const std::string folder = repo.path() + "/" + run.folder;
    const Ran ran = run_program({programs().pickygit}, folder);
    CHECK(ran.status == 0);
    CHECK(ran.err == "");
    CHECK(ran.out.ends_with("}\n"));
    const ApprovalTests::Options json =
        ApprovalTests::Options().fileOptions().withFileExtension(".json").withNamer(
            ApprovalTests::TemplatedCustomNamer::create("tests/bin/plan_test.plan_json." +
                                                        run.name +
                                                        ".{ApprovedOrReceived}.{FileExtension}"));
    CHECK_NOTHROW(ApprovalTests::Approvals::verify(ran.out.substr(0, ran.out.size() - 1), json));
    if (path_exists("/dev/full")) {
      CHECK(run_program({programs().pickygit}, folder, {}, Full::out) == cannot_write);
    }
  }
}
}
