#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <sstream>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/plan/trees.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/write/trees.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
struct Past {
  std::vector<TreeStep> steps{};
  std::vector<std::string> trees{};
};

Past past_of(const std::string& folder, const std::string& range) {
  Past past{};
  const std::string log = said(folder, {"log", "--reverse", "--first-parent", "-m", "--raw",
                                        "--no-renames", "--no-abbrev", "--format=%x01%T", range});
  for (const auto part : std::views::split(log, '\n')) {
    const std::string line(part.begin(), part.end());
    if (line.starts_with('\x01')) {
      past.trees.push_back(line.substr(1));
      past.steps.emplace_back();
    }
    if (line.starts_with(':')) {
      std::istringstream words(line);
      std::string old{};
      Entry entry{.path = line.substr(line.find('\t') + 1), .mode = {}, .id = {}, .text = {}};
      std::string kind{};
      words >> old >> entry.mode >> old >> entry.id >> kind;
      if (kind == "D") {
        past.steps.back().removed.push_back(entry.path);
      } else {
        past.steps.back().entries.push_back(entry);
      }
    }
  }
  return past;
}

std::vector<Draft> drafts_in(const std::string& folder, const std::optional<std::string>& base,
                             const std::vector<TreeStep>& steps) {
  const Result<std::vector<Draft>> drafts = write_trees(repo_of(folder), base, steps);
  REQUIRE(drafts);
  return *drafts;
}

std::string listed(const std::string& folder, const std::string& tree) {
  return said(folder, {"ls-tree", "-r", "--format=%(objectmode) %(path)", tree});
}
}

TEST_CASE("forty real commits, written as steps, give the trees their authors committed") {
  const Folder folder = real_tip("hono", "92a154668f..");
  const std::string base = said(folder.path(), {"rev-parse", "HEAD~40"});
  const std::string refs = said(folder.path(), {"for-each-ref"});
  Past past = past_of(folder.path(), base + "..HEAD");
  REQUIRE(past.trees.size() == 40);
  for (std::size_t at = 0; at < past.steps.size(); at += 5) {
    for (Entry& entry : past.steps[at].entries | std::views::take(1)) {
      entry.text = run_git(folder.path(), {"cat-file", "blob", entry.id}).out;
      entry.id.clear();
    }
  }
  const std::vector<Draft> drafts = drafts_in(folder.path(), base, past.steps);
  std::vector<std::string> trees{};
  std::string commits{};
  for (const Draft& draft : drafts) {
    trees.push_back(draft.tree);
    commits += draft.commit + " " + draft.tree + "\n";
  }
  CHECK(trees == past.trees);
  CHECK(said(folder.path(),
             {"log", "--reverse", "--format=%H %T", base + ".." + drafts.back().commit}) +
            "\n" ==
        commits);
  CHECK(said(folder.path(), {"for-each-ref"}) == refs);
}

TEST_CASE("steps on a branch without a commit write every kind of entry, in sha1 and sha256") {
  for (const std::string& format : {std::string("sha1"), std::string("sha256")}) {
    CAPTURE(format);
    const Folder folder = empty_repo(format);
    const std::string id = said(folder.path(), {"hash-object", "-w", "--stdin"}, "kept\n");
    const std::vector<Draft> drafts = drafts_in(
        folder.path(), std::nullopt,
        {{.removed = {},
          .entries = {{.path = "a", .mode = "100644", .id = {}, .text = "one\r\ntwo"},
                      {.path = "empty", .mode = "100644", .id = {}, .text = {}},
                      {.path = "link", .mode = "120000", .id = {}, .text = "a"},
                      {.path = "sub", .mode = "160000", .id = id, .text = {}}}},
         {.removed = {"a"},
          .entries = {{.path = "a/b", .mode = "100644", .id = {}, .text = "in a folder\n"}}},
         {.removed = {"a/b", "sub"},
          .entries = {{.path = "a", .mode = "100755", .id = id, .text = {}}}},
         {.removed = {"a", "empty", "link"}, .entries = {}}});
    REQUIRE(drafts.size() == 4);
    CHECK(listed(folder.path(), drafts[0].tree) ==
          "100644 a\n100644 empty\n120000 link\n160000 sub");
    CHECK(listed(folder.path(), drafts[1].tree) ==
          "100644 a/b\n100644 empty\n120000 link\n160000 sub");
    CHECK(listed(folder.path(), drafts[2].tree) == "100755 a\n100644 empty\n120000 link");
    CHECK(listed(folder.path(), drafts[3].tree).empty());
    CHECK(run_git(folder.path(), {"cat-file", "blob", drafts[0].commit + ":a"}).out ==
          "one\r\ntwo");
    CHECK(run_git(folder.path(), {"cat-file", "blob", drafts[1].commit + ":a/b"}).out ==
          "in a folder\n");
    CHECK(run_git(folder.path(), {"cat-file", "blob", drafts[2].commit + ":a"}).out == "kept\n");
    CHECK(said(folder.path(), {"for-each-ref"}).empty());
  }
}

TEST_CASE("any file name git holds can be written and removed") {
  const Folder folder = empty_repo();
  std::vector<std::string> names{"--stdin", "-rf", "caf\xc3\xa9", "sp ace"};
  if (posix()) {
    names.insert(names.end(), {"back\\slash", "new\nline", "quo\"te", "tab\t"});
  }
  std::ranges::sort(names);
  TreeStep added{};
  for (const std::string& name : names) {
    added.entries.push_back({.path = name, .mode = "100644", .id = {}, .text = name});
  }
  const std::vector<Draft> drafts =
      drafts_in(folder.path(), std::nullopt, {added, {.removed = names, .entries = {}}});
  std::string all{};
  for (const std::string& name : names) {
    all += name + '\0';
  }
  CHECK(run_git(folder.path(), {"ls-tree", "-z", "--name-only", drafts[0].tree}).out == all);
  CHECK(listed(folder.path(), drafts[1].tree).empty());
}

TEST_CASE("a rename that only changes case is kept where the file system ignores case") {
  const Folder folder = empty_repo();
  said(folder.path(), {"config", "core.ignorecase", "true"});
  write_file(folder.path() + "/docs/guide.txt", "x\n");
  write_file(folder.path() + "/src/a.c", "x\n");
  const std::string base = committed(folder.path(), "base");
  const std::vector<Draft> drafts =
      drafts_in(folder.path(), base,
                {{.removed = {"docs/guide.txt"},
                  .entries = {{.path = "docs/Guide.txt", .mode = "100644", .id = {}, .text = "x\n"},
                              {.path = "SRC/b.c", .mode = "100644", .id = {}, .text = "x\n"}}}});
  CHECK(listed(folder.path(), drafts[0].tree) ==
        "100644 SRC/b.c\n100644 docs/Guide.txt\n100644 src/a.c");
}

TEST_CASE("steps git refuses fail with git's line and leave no ref") {
  const Folder folder = empty_repo();
  const std::vector<TreeStep> steps{
      {.removed = {},
       .entries = {{.path = "a", .mode = "100644", .id = std::string(40, '1'), .text = {}}}}};
  CHECK(usage_error(write_trees(repo_of(folder.path()), std::nullopt, steps))
            .starts_with("git fast-import failed: fatal: "));
  CHECK(said(folder.path(), {"for-each-ref"}).empty());
}
}
