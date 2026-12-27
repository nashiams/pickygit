#include <doctest/doctest.h>

#include <string>

#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/change/cobra.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
Repo filtered(const Folder& folder, const std::string& clean) {
  write_file(folder.path() + "/.git/info/attributes", ".github/workflows/test.yml filter=x\n");
  CHECK(run_git(folder.path(), {"config", "filter.x.clean", clean}).status == 0);
  return find_repo(git_in(folder.path())).value_or(Repo{});
}
}

TEST_CASE("a clean filter that writes to stderr gives the text it filtered") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = filtered(folder, "set -e; echo note >&2; sed s/v8.0.0/V8.0.0/");
  CHECK(read_change(repo).value_or(Uncommitted{}).diff == shouted_cobra_diff());
}

TEST_CASE("a required clean filter that fails gives its own error line, and only once") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = filtered(folder, "echo 'error: the test stops' >&2; exit 1");
  CHECK(run_git(folder.path(), {"config", "filter.x.required", "true"}).status == 0);
  CHECK(usage_error(read_change(repo)) == "git add failed: error: the test stops");
}

TEST_CASE("a required clean filter that is killed gives git add's empty error line" *
          doctest::skip(!posix())) {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = filtered(folder, "kill -9 $PPID");
  CHECK(run_git(folder.path(), {"config", "filter.x.required", "true"}).status == 0);
  CHECK(usage_error(read_change(repo)) == "git add failed: ");
}
}
