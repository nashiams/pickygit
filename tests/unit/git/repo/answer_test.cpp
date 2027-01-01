#include <doctest/doctest.h>

#include <string>

#include "fixture.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
TEST_CASE("an answer without a top level and a git dir is refused with its first line" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Git git{folder.path() + "/git", folder.path()};
  for (const std::string answer : {"", "/top\n", "/top\n--//\n"}) {
    CAPTURE(answer);
    make_script(git.program, "#!/bin/sh\nprintf '" + answer + "'\n");
    CHECK(usage_error(find_repo(git)) ==
          "git rev-parse failed: unexpected answer '" + answer.substr(0, 4) + "'");
  }
}
}
