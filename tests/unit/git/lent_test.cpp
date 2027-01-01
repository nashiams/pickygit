#include <doctest/doctest.h>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/git.hpp"

namespace pickygit {
TEST_CASE("a lent run talks to its caller" * doctest::skip()) {
  const Folder folder = temp_folder();
  const Git git = git_in(folder.path());
  CHECK(git.run_lent({"hash-object", "--stdin"}).transform(one_line) ==
        one_line(run_git(folder.path(), {"hash-object", "--stdin"}, "typed\n").out));
  CHECK(usage_error(git.run_lent({"-c", "a.b=c", "hash-object", "missing"})) ==
        "git hash-object failed: exit 128");
  const Git nowhere{git.program, folder.path() + "/missing"};
  CHECK(usage_error(nowhere.run_lent({"version"})) == usage_error(nowhere.run({"version"})));
}
}
