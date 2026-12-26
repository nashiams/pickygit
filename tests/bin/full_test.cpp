#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"
#include "runs.hpp"

namespace pickygit {
TEST_CASE("every call that prints exits 1 with one line on stderr when stdout is full" *
          doctest::skip(!path_exists("/dev/full"))) {
  const Ran cannot_write{1, "", "pickygit: cannot write to stdout\n"};
  const std::vector<std::string> version{programs().pickygit, "--version"};
  const Ran printed = run_program(version);
  CHECK(printed.status == 0);
  CHECK(printed.out != "");
  CHECK(run_program(version, ".", {}, Full::out) == cannot_write);
  for (const Run& run : runs()) {
    CAPTURE(run.name);
    const Folder repo = prepared(run);
    const std::string folder = repo.path() + "/" + run.folder;
    const Ran planned = run_program({programs().pickygit}, folder);
    CHECK(planned.status == 0);
    CHECK(planned.out != "");
    CHECK(run_program({programs().pickygit}, folder, {}, Full::out) == cannot_write);
  }
}
}
