#include "app/plan.hpp"

#include <doctest/doctest.h>

#include <string>
#include <utility>

#include "changes.hpp"
#include "core/base.hpp"
#include "core/plan/plan.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
#include "planned.hpp"

namespace pickygit {
namespace {
std::string pointer(char digit) {
  return "version https://git-lfs.github.com/spec/v1\noid sha256:" + std::string(64, digit) +
         "\nsize 12345\n";
}

void commit_all(const std::string& folder) {
  CHECK(run_git(folder, {"add", "-A"}).status == 0);
  CHECK(run_git(folder, {"commit", "-q", "-m", "more"}).status == 0);
}
}

TEST_CASE("rules/mixed plans assets, config, code with its test, a deletion and a migration") {
  const Folder repo = fixture("rules/mixed");
  CHECK(shown_in(repo.path()) ==
        Shown{"mechanical: assets/README.md assets/icon.png assets/logo.png",
              "mechanical: fonts/b.woff", "settings.json", "src/latest.ts",
              "src/helper.test.ts src/helper.ts", "src/tools.ts", "src/app.ts", "src/old.ts",
              "db/migrations/002_add_users.sql"});
}

TEST_CASE("two runs give the same plan and leave git status as it was") {
  const Folder repo = fixture("rules/mixed");
  const std::string status = run_git(repo.path(), {"status", "--porcelain"}).out;
  const Planned first = planned_in(repo.path());
  const Planned second = planned_in(repo.path());
  CHECK(first.plan == second.plan);
  CHECK(first.base == second.base);
  CHECK(first.tree == second.tree);
  CHECK(first.branch == "main");
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == status);
}

TEST_CASE("nothing uncommitted gives a plan with no commits") {
  const Folder repo = fixture("states/clean");
  const Planned planned = planned_in(repo.path());
  CHECK(planned.files.empty());
  CHECK(planned.plan == Plan{});
}

TEST_CASE("git lfs files are binary assets that count their pointers' bytes") {
  const Folder repo = fixture("states/clean");
  write_file(repo.path() + "/old.png", pointer('1'));
  commit_all(repo.path());
  remove_file(repo.path() + "/old.png");
  write_file(repo.path() + "/.gitattributes", "*.svg filter=lfs\n");
  write_file(repo.path() + "/logo.png", pointer('2'));
  write_file(repo.path() + "/icon.svg", "<svg>raw</svg>\n");
  const Planned planned = planned_in(repo.path());
  CHECK(shown(planned.files, planned.plan) ==
        Shown{"mechanical: .gitattributes icon.svg logo.png old.png"});
  const Counts counts = count(planned.files, planned.plan);
  CHECK(counts.binary_files == 3);
  CHECK(counts.binary_bytes == 145);
  CHECK(counts.total == Count{.files = 4, .lines = 1});
}

TEST_CASE("a text file renamed into a binary one is a binary asset") {
  const Folder repo = fixture("states/clean");
  std::string lines;
  for (int line = 0; line < 20; ++line) {
    lines += "line " + std::to_string(line) + "\n";
  }
  write_file(repo.path() + "/notes.txt", lines);
  commit_all(repo.path());
  move_file(repo.path() + "/notes.txt", repo.path() + "/notes.bin");
  write_file(repo.path() + "/notes.bin", lines + std::string(1, '\0'));
  const Planned planned = planned_in(repo.path());
  REQUIRE(planned.files.size() == 1);
  CHECK(planned.files[0].diff.old_path == "notes.txt");
  CHECK(shown(planned.files, planned.plan) == Shown{"mechanical: notes.bin"});
}

TEST_CASE("a submodule is config, new, moved or deleted, even when it is named like code") {
  const Folder repo = fixture("states/clean");
  {
    const Folder gone(repo.path() + "/gone.ts");
    for (const std::string name : {"gone.ts", "old.ts"}) {
      CHECK(run_git(repo.path(), {"init", "-q", name}).status == 0);
      CHECK(
          run_git(repo.path() + "/" + name, {"commit", "-q", "--allow-empty", "-m", name}).status ==
          0);
    }
    commit_all(repo.path());
  }
  move_file(repo.path() + "/old.ts", repo.path() + "/moved.ts");
  CHECK(run_git(repo.path(), {"init", "-q", "vendor.ts"}).status == 0);
  CHECK(run_git(repo.path() + "/vendor.ts", {"commit", "-q", "--allow-empty", "-m", "vendor"})
            .status == 0);
  write_file(repo.path() + "/a.ts", "export const a = 1;\n");
  CHECK(shown_in(repo.path()) == Shown{"vendor.ts", "gone.ts", "moved.ts", "a.ts"});
}

TEST_CASE("a deleted file goes after the files that imported it, from where they were") {
  const Folder repo = fixture("states/clean");
  const std::string shared =
      "export const one = 1;\nexport const two = 2;\nexport const three = 3;\n";
  write_file(repo.path() + "/src/lib/gone.ts", "export const gone = 1;\n");
  write_file(repo.path() + "/src/lib/user.ts", "import { gone } from \"./gone\";\n" + shared);
  commit_all(repo.path());
  remove_file(repo.path() + "/src/lib/gone.ts");
  move_file(repo.path() + "/src/lib/user.ts", repo.path() + "/src/user.ts");
  write_file(repo.path() + "/src/user.ts", shared);
  CHECK(shown_in(repo.path()) == Shown{"src/user.ts", "src/lib/gone.ts"});
}

TEST_CASE("diff text that can't be read, or a path that isn't UTF-8, is refused") {
  const Folder folder = fixture("states/clean");
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const std::string base = "4b825dc642cb6eb9a060e54bf8d69288fbee4904";
  CHECK(usage_error(plan_diff(
            repo,
            Uncommitted{.base = base, .tree = base, .diff = "not a diff\n", .branch = "main"})) ==
        "cannot read git's diff output");
  const std::string diff =
      "diff --git a/caf\xFF"
      "e.txt b/caf\xFF"
      "e.txt\n"
      "new file mode 100644\n"
      "index 0000000000000000000000000000000000000000..e69de29bb2d1d6434b8b29ae775ad8c2e48c5391\n";
  CHECK(usage_error(plan_diff(
            repo, Uncommitted{.base = base, .tree = base, .diff = diff, .branch = "main"})) ==
        "path is not UTF-8: caf\\xFFe.txt");
  const std::string bad = std::string("caf") + '\xFF' + "e.txt";
  const std::string good = "cafe.txt";
  for (const auto& [from, to] : {std::pair{bad, good}, std::pair{good, bad}}) {
    const std::string renamed = "diff --git a/" + from + " b/" + to +
                                "\nsimilarity index 100%\nrename from " + from + "\nrename to " +
                                to + "\n";
    CHECK(usage_error(plan_diff(
              repo, Uncommitted{.base = base, .tree = base, .diff = renamed, .branch = "main"})) ==
          "path is not UTF-8: caf\\xFFe.txt");
  }
}
}
