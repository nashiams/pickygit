#include <doctest/doctest.h>

#include <string>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
TEST_CASE("a clean filter that writes to stderr gives the text it filtered") {
  const Folder folder = fixture("states/basic");
  write_file(folder.path() + "/.git/info/attributes", "a.txt filter=x\n");
  CHECK(run_git(folder.path(), {"config", "filter.x.clean", "set -e; echo note >&2; tr a-z A-Z"})
            .status == 0);
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  CHECK(read_change(repo).value_or(Uncommitted{}).diff ==
        "diff --git a/a.txt b/a.txt\n"
        "index 0ff3bbb9c8bba2291654cd64067fa417ff54c508..694af388dd14da621ea1ab382eb360e3444f8d45 "
        "100644\n"
        "--- a/a.txt\n"
        "+++ b/a.txt\n"
        "@@ -7,7 +7,7 @@\n"
        " 7\n 8\n 9\n-10\n+TEN\n 11\n 12\n 13\n");
}

TEST_CASE("a required clean filter that fails gives its own error line, and only once") {
  const Folder folder = fixture("states/basic");
  write_file(folder.path() + "/.git/info/attributes", "a.txt filter=x\n");
  CHECK(run_git(folder.path(),
                {"config", "filter.x.clean", "echo 'error: the test stops' >&2; exit 1"})
            .status == 0);
  CHECK(run_git(folder.path(), {"config", "filter.x.required", "true"}).status == 0);
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  CHECK(usage_error(read_change(repo)) == "git add failed: error: the test stops");
  if (posix()) {
    CHECK(run_git(folder.path(), {"config", "filter.x.clean", "kill -9 $PPID"}).status == 0);
    CHECK(usage_error(read_change(repo)) == "git add failed: ");
  }
}
}
