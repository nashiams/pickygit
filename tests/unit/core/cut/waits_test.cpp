#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/cut/marked.hpp"
#include "core/names/written.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"

namespace pickygit {
namespace {
std::string path_of(std::uint32_t at, const std::string& folder = "") {
  return folder + std::string(3, static_cast<char>('a' + at)) + ".py";
}

Written two_functions(const std::string& path) {
  const std::string name = path.substr(path.size() - 6, 3);
  return marked(path, " def load" + name + "(path):\n-    gone" + name + "()\n+    come" + name +
                          "()\n \n def total" + name + "(items):\n-    left" + name +
                          "()\n+    right" + name + "()\n");
}

Problems problems_in(const std::vector<Written>& change, const Plan& planned) {
  return problems_of(changes_of(change), planned);
}

Shown cuts_by_name(const std::vector<Written>& change, const Sample& sample = {}) {
  const Plan whole = placed(std::vector<std::uint32_t>(change.size()));
  return shown_in(change, cut_of(change, whole, sample, links_in(change, sample)));
}
}

TEST_CASE("the files of a commit stay whole when one of them waits for another") {
  std::vector<Written> change{two_functions("src/aaa.py"), two_functions("src/bbb.py"),
                              two_functions("src/ccc.py")};
  const Plan whole = placed({0, 0, 1});
  CHECK(cut_of(change, whole).commits.size() == 5);
  change[1].file.uses({"src/bbb.py"});
  CHECK(cut_of(change, whole).commits.size() == 5);
  change[1].file.uses({"src/aaa.py"});
  CHECK(cut_of(change, whole).commits.size() == 3);
}

TEST_CASE("a new name stays in one commit with the test that uses it") {
  const std::vector<Written> change{marked("loader.py", R"( def alpha(path):
-    opened = 1
+    opened = 2

 def beta(items):
-    amount = 3
+    Config = 4
)"),
                                    marked("test_loader.py", R"( from src import loader

 def test_beta():
-    pass
+    check(loader.Config)
)")};
  const Sample common = sampled(4, 4, "config");
  CHECK(waits_in(change, common) == Shown{"test_loader.py > loader.py"});
  CHECK(cuts_by_name(change, common) == Shown{"loader.py:1 test_loader.py:1"});
}

TEST_CASE("a new name stays with a test that uses it and never names its file") {
  const std::vector<Written> change{marked("store/x.go", R"( func alpha(path string) {
-	opened = 1
+	opened = 2
 }

 func beta(items int) {
-	amount = 3
+	Config = 4
 }
)"),
                                    marked("store/x_test.go", R"( func TestBeta(t int) {
-	t = 5
+	check(Config)
 }
)")};
  const Sample common = sampled(4, 4, "config");
  CHECK(waits_in(change, common) == Shown{});
  CHECK(cuts_by_name(change, common) ==
        Shown{"store/x.go:1/3-4 store/x_test.go:1", "store/x.go:1/1-2"});
}

TEST_CASE("a renamed file stays in one commit with the line that names its new path") {
  const std::vector<Written> change{marked("main.py", R"( def alpha(path):
-    opened = 1
+    opened = 2

 def beta(items):
-    run("tools/helper.py")
+    run("tools/support.py")
)"),
                                    moved("tools/helper.py", "tools/support.py", "step = 1\n")};
  CHECK(cuts_by_name(change) == Shown{"main.py:1 tools/support.py:0"});
}

TEST_CASE("a file is deleted in one commit with the last line that names it") {
  const std::vector<Written> change{
      marked("main.py", R"( def alpha(path):
-    opened = 1
+    inner = wombat(quokka)

 def beta(items):
-    run("tools/helper.py")
+    amount = 3
)"),
      erased("tools/helper.py", "def inner():\n    wombat(quokka)\n")};
  CHECK(cuts_by_name(change) == Shown{"main.py:1 tools/helper.py:1"});
}

TEST_CASE("files stay whole in a loop too large for one commit, so its warnings stay warnings") {
  std::vector<Written> change;
  for (std::uint32_t at = 0; at < 18; ++at) {
    change.push_back(two_functions(path_of(at)));
  }
  const Plan whole = placed(plan_detail::index_list(18));
  CHECK(cut_of(change, whole).commits.size() == 36);
  for (std::uint32_t at = 0; at < 17; ++at) {
    change[at].file.uses({path_of((at + 1) % 17)});
  }
  const Problems before = problems_in(change, whole);
  CHECK(before.order.empty());
  CHECK(before.warnings.size() == 16);
  const Plan now = cut_of(change, whole);
  CHECK(now.commits.size() == 19);
  CHECK((problems_in(change, now) == before));
}

TEST_CASE("a file that goes with a migration before the file it waits for stays whole") {
  std::vector<Written> change{marked("db/migrations/1.py", "+create()\n"),
                              two_functions("src/aaa.py"), two_functions("src/bbb.py")};
  const Plan whole = placed({0, 0, 1});
  CHECK(cut_of(change, whole).commits.size() == 4);
  change[1].file.uses({"src/bbb.py"});
  CHECK((problems_in(change, whole) == Problems{}));
  const Plan now = cut_of(change, whole);
  CHECK(now.commits.size() == 2);
  CHECK((problems_in(change, now) == Problems{}));
}

TEST_CASE("cutting the files of a planned change adds no problem and turns no warning into one") {
  std::mt19937 random(5);
  const auto below = [&random](std::uint32_t limit) {
    return static_cast<std::uint32_t>(random() % limit);
  };
  std::size_t warnings = 0;
  std::size_t cuts = 0;
  for (std::uint32_t round = 0; round < 400; ++round) {
    CAPTURE(round);
    std::vector<std::string> paths;
    for (std::uint32_t at = 0; at < 24; ++at) {
      paths.push_back(path_of(at, below(8) == 0 ? "db/migrations/" : "src/"));
    }
    const std::uint32_t most = 1 + below(6);
    std::vector<Written> change;
    for (const std::string& path : paths) {
      change.push_back(two_functions(path));
      for (std::uint32_t wait = below(most); wait > 0; --wait) {
        change.back().file.uses({paths[below(24)]}, below(3));
      }
    }
    const Plan whole = plan(changes_of(change));
    const Plan now = cut_of(change, whole);
    const Problems before = problems_in(change, whole);
    const Problems after = problems_in(change, now);
    REQUIRE(before.order.empty());
    REQUIRE(after.order.empty());
    REQUIRE(after.warnings.size() == before.warnings.size());
    warnings += before.warnings.size();
    cuts += now.commits.size() - whole.commits.size();
  }
  CHECK(warnings > 100);
  CHECK(cuts > 400);
}
}
