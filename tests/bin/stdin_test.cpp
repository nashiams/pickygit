#include <doctest/doctest.h>

#include <functional>
#include <reproc++/drain.hpp>
#include <reproc++/reproc.hpp>
#include <string>
#include <system_error>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"
#include "runs.hpp"

namespace pickygit {
namespace {
Ran planned_with(const std::string& folder, bool held_open) {
  reproc::options options{};
  options.redirect.in.type = held_open ? reproc::redirect::pipe : reproc::redirect::discard;
  options.redirect.out.type = reproc::redirect::pipe;
  options.redirect.err.type = reproc::redirect::pipe;
  options.working_directory = folder.c_str();
  options.deadline = reproc::milliseconds(30000);
  reproc::process process{};
  REQUIRE(process.start(std::vector<std::string>{programs().pickygit}, options) ==
          std::error_code{});
  Ran ran{};
  CHECK(!reproc::drain(process, reproc::sink::string(ran.out), reproc::sink::string(ran.err)));
  const auto [status, error] = process.wait(reproc::deadline);
  CHECK(!error);
  ran.status = status;
  return ran;
}
}

TEST_CASE("a stdin held open and never written gives the same plan as no stdin") {
  const std::vector<std::function<Folder()>> repos{cobra_change,
                                                   [] { return fixture("states/unborn"); }};
  for (const std::function<Folder()>& repo : repos) {
    const Folder quiet = repo();
    const Folder open = repo();
    const Ran nothing = planned_with(quiet.path(), false);
    CHECK(nothing.status == 0);
    CHECK(nothing.out.ends_with("}\n"));
    CHECK(planned_with(open.path(), true) == nothing);
  }
}

TEST_CASE("a git run with the terminal lent to it reads the caller's own") {
  const Ran ran = run_program({programs().unit, "--no-intro", "--no-skip",
                               "--test-case=a lent run reads its caller's input"},
                              ".", "typed\n");
  CHECK_MESSAGE(ran.status == 0, ran.out);
}
}
