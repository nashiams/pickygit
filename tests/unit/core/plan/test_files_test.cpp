#include <doctest/doctest.h>

#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
bool joins(const std::string& path) {
  const std::vector<ChangedFile> files{Change(path).uses({"lib/z.cpp"}), Change("lib/z.cpp")};
  return plan(files).commits.size() == 1;
}
}

TEST_CASE("card-fonts.spec.ts, renamed with no changed lines, joins card-fonts.ts") {
  const std::string lib = "libs/automator/actions/src/lib/autonomous-aging/";
  const std::vector<ChangedFile> files{
      Change(lib + "card-fonts.spec.ts").from(lib + "fonts.spec.ts").uses({lib + "card-fonts.ts"}),
      Change(lib + "card-fonts.ts").hunk(1, 2), Change(lib + "a.ts").hunk(1, 2)};
  CHECK(plan(files) == placed({1, 1, 0}));
}

TEST_CASE("a test importing two changed files joins the one placed later") {
  const Shown expected{"b/x.go", "a/y.go c/both_test.go"};
  CHECK(shown({Change("c/both_test.go").uses({"b/x.go", "a/y.go"}),
               Change("a/y.go").uses({"b/x.go"}), Change("b/x.go")}) == expected);
  CHECK(shown({Change("b/x.go"), Change("a/y.go").uses({"b/x.go"}),
               Change("c/both_test.go").uses({"a/y.go", "b/x.go"})}) == expected);
}

TEST_CASE("a test importing no changed file stands alone, placed like any edited file") {
  CHECK(shown({Change("m/lonely_test.go"), Change("z/y.go"), Change("a/x.go")}) ==
        Shown{"a/x.go", "m/lonely_test.go", "z/y.go"});
}

TEST_CASE("a test joins the commit placed last among everything it imports, tests included") {
  CHECK(shown({Change("tests/test_a.py").uses({"tests/zz_helpers.py"}),
               Change("tests/zz_helpers.py")}) == Shown{"tests/test_a.py tests/zz_helpers.py"});
  CHECK(shown({Change("src/a.py"), Change("tests/helper.py"),
               Change("tests/test_a.py").uses({"src/a.py", "tests/helper.py"})}) ==
        Shown{"src/a.py", "tests/helper.py tests/test_a.py"});
  CHECK(shown({Change("src/a.py"), Change("src/x.py"), Change("tests/h.py").uses({"src/x.py"}),
               Change("tests/test_a.py").uses({"src/a.py", "tests/h.py"})}) ==
        Shown{"src/a.py", "src/x.py tests/h.py tests/test_a.py"});
  CHECK(
      shown({Change("src/a.py").old_mode(""), Change("src/b.py"),
             Change("tests/h2.py").uses({"src/b.py"}), Change("tests/h1.py").uses({"tests/h2.py"}),
             Change("tests/test_a.py").old_mode("").uses({"src/a.py", "tests/h1.py"})}) ==
      Shown{"src/a.py", "src/b.py tests/h1.py tests/h2.py tests/test_a.py"});
  CHECK(shown({Change("a_test.py").uses({"tests/h.py"}), Change("tests/h.py").uses({"src/z.py"}),
               Change("src/z.py")}) == Shown{"a_test.py src/z.py tests/h.py"});
  const ChangedFile helper = Change("tests/h.py").uses({"lib/b.py", "src/z.py"});
  const ChangedFile test = Change("a_test.py").uses({"tests/h.py"});
  const Shown expected{"lib/b.py", "a_test.py src/z.py tests/h.py"};
  CHECK(shown({Change("lib/b.py"), Change("src/z.py"), helper, test}) == expected);
  CHECK(shown({test, helper, Change("src/z.py"), Change("lib/b.py")}) == expected);
}

TEST_CASE("tests that import each other join one commit together") {
  CHECK(shown({Change("src/a.py"), Change("src/b.py"),
               Change("tests/test_a.py").uses({"src/a.py", "tests/test_b.py"}),
               Change("tests/test_b.py").uses({"src/b.py", "tests/test_a.py"})}) ==
        Shown{"src/a.py", "src/b.py tests/test_a.py tests/test_b.py"});
  CHECK(shown({Change("src/a.py"), Change("tests/h1.py").uses({"tests/h2.py"}),
               Change("tests/h2.py").uses({"tests/h1.py"}),
               Change("tests/test_a.py").uses({"src/a.py", "tests/h1.py"})}) ==
        Shown{"src/a.py", "tests/h1.py tests/h2.py tests/test_a.py"});
}

TEST_CASE("whatever waits on a test waits on every file the test's commit waits for") {
  const ChangedFile gone = Change("src/old.py").new_mode("");
  CHECK(shown({gone, Change("tests/test_x.py").uses({"src/x.py"}).used({"src/old.py"}),
               Change("src/x.py"), Change("zz.py"), Change("db/migrations/1.sql").code(false)}) ==
        Shown{"src/x.py tests/test_x.py", "src/old.py", "zz.py", "db/migrations/1.sql"});
  const ChangedFile helper =
      Change("tests/h.py").uses({"lib/b.py", "src/z.py"}).used({"src/old.py"});
  const Shown expected{"lib/b.py", "src/z.py tests/h.py", "src/old.py"};
  CHECK(shown({Change("lib/b.py"), Change("src/z.py"), helper, gone}) == expected);
  CHECK(shown({gone, helper, Change("src/z.py"), Change("lib/b.py")}) == expected);
  CHECK(shown({Change("src/y.py"), Change("tests/t2.py").uses({"src/y.py"}),
               Change("tests/t1.py").uses({"tests/t2.py"}).used({"src/old.py"}), gone,
               Change("zz.py")}) ==
        Shown{"src/y.py tests/t1.py tests/t2.py", "src/old.py", "zz.py"});
}

TEST_CASE("a deleted test goes after the files whose old versions imported it") {
  CHECK(shown({Change("test/mock.hpp").new_mode(""),
               Change("src/main.cpp").used({"test/mock.hpp"})}) ==
        Shown{"src/main.cpp", "test/mock.hpp"});
  CHECK(
      shown(
          {Change("src/a.py").old_mode(""), Change("src/b.py"),
           Change("tests/helpers.py").new_mode(""),
           Change("tests/helpers.py/test_x.py").old_mode("").uses({"src/a.py"}),
           Change("tests/test_b.py").uses({"src/b.py"}).used({"tests/helpers.py", "src/b.py"})}) ==
      Shown{"src/a.py", "src/b.py tests/helpers.py tests/helpers.py/test_x.py tests/test_b.py"});
}

TEST_CASE("the folder after a commit with a test is its non-test file's") {
  CHECK(shown({Change("b/x.ts"), Change("a/x.spec.ts").uses({"b/x.ts"}), Change("a/z.ts"),
               Change("b/y.ts"), Change("c/u.ts").uses({"b/x.ts"})}) ==
        Shown{"a/x.spec.ts b/x.ts", "b/y.ts", "a/z.ts", "c/u.ts"});
}

TEST_CASE("a test that joins a commit never takes a turn of its own") {
  CHECK(shown({Change("z/y_test.go").old_mode("").uses({"c/y.go"}), Change("a/k.go"),
               Change("z/w.go"), Change("c/y.go")}) ==
        Shown{"a/k.go", "c/y.go z/y_test.go", "z/w.go"});
}

TEST_CASE("a test that joins an asset commit takes its kind away") {
  std::vector<ChangedFile> files{Change("assets/logo.png").code(false).binary(true),
                                 Change("assets/icon.png").code(false).binary(true)};
  CHECK(shown(files) == Shown{"mechanical: assets/icon.png assets/logo.png"});
  files.push_back(Change("assets/logo.test.ts").uses({"assets/logo.png"}));
  CHECK(shown(files) == Shown{"assets/icon.png assets/logo.png assets/logo.test.ts"});
}

TEST_CASE("each naming convention is recognized, and so is a test folder") {
  for (const std::string path : {"card-fonts.spec.ts", "a/x.test.ts", "x_test.go", "test_card.py",
                                 "a/test_x.py", "a/x_test.py", "x_test.cpp", "card.test.cpp",
                                 "tests/x.cpp", "a/tests/x.cpp", "test/x.go", "a/test/b/x.go"}) {
    CAPTURE(path);
    CHECK(joins(path));
  }
  for (const std::string path :
       {"xspec.ts", "latest.ts", "xtest.go", "xtest.py", "xtest.cpp", "testing.py", "test_happy",
        "test_x.ts", "x.spec.js", "unittests/x.cpp", "testsuite/x.cpp", "latest/x.cpp",
        "testing/x.cpp", "test_dir/x.py", "tests/migrations/x_test.py"}) {
    CAPTURE(path);
    CHECK_FALSE(joins(path));
  }
  CHECK(shown({Change("src/helpers.cpp").from("test/helpers.cpp").uses({"src/core.cpp"}),
               Change("src/core.cpp")}) == Shown{"src/core.cpp", "src/helpers.cpp"});
}

TEST_CASE("a non-code file under tests/ stays config") {
  CHECK(shown({Change("a.cpp"), Change("tests/data.json").code(false)}) ==
        Shown{"tests/data.json", "a.cpp"});
  CHECK(shown({Change("tests/x_test.py").uses({"tests/data.json"}),
               Change("tests/data.json").code(false)}) == Shown{"tests/data.json tests/x_test.py"});
}

TEST_CASE("a test that shares a path with a non-test file stays in that file's commit") {
  CHECK(shown({Change("tests/x_test.py").old_mode("").uses({"src/a.py"}),
               Change("tests").new_mode(""), Change("src/a.py")}) ==
        Shown{"src/a.py", "tests tests/x_test.py"});
  CHECK(
      shown({Change("tests/q/b.py").old_mode("").uses({"src/x.py"}), Change("tests/q").new_mode(""),
             Change("tests/q/r.py").from("tests/p/r.py"), Change("tests/p").new_mode(""),
             Change("tests/p/data.json").code(false).old_mode(""), Change("src/x.py")}) ==
      Shown{"src/x.py", "tests/p tests/p/data.json tests/q tests/q/b.py tests/q/r.py"});
}

TEST_CASE("a path whose files are all tests is one commit, joined to every file they import") {
  CHECK(shown({Change("tests/a.py").new_mode(""),
               Change("tests/a.py/x_test.py").old_mode("").uses({"src/x.py"}),
               Change("src/x.py")}) == Shown{"src/x.py tests/a.py tests/a.py/x_test.py"});
}

TEST_CASE("a deleted asset whose old importer is a test joined to its own commit stays first") {
  const ChangedFile old_png = Change("assets/old.png").code(false).binary(true).new_mode("");
  const ChangedFile new_png = Change("assets/new.png").code(false).binary(true).old_mode("");
  const ChangedFile ui =
      Change("tests/ui.test.ts").uses({"assets/new.png"}).used({"assets/old.png"});
  const Shown expected{"assets/new.png assets/old.png tests/ui.test.ts", "app.ts"};
  CHECK(shown({old_png, new_png, Change("app.ts"), ui}) == expected);
  CHECK(shown({ui, Change("app.ts"), new_png, old_png}) == expected);
  CHECK(shown({old_png, new_png, Change("app.ts"),
               Change("src/ui.ts").uses({"assets/new.png"}).used({"assets/old.png"})}) ==
        Shown{"app.ts", "assets/new.png assets/old.png src/ui.ts"});
}

TEST_CASE("a deleted config whose old importer joins a commit at the front stays at the front") {
  const ChangedFile settings = Change("config/settings.json").code(false);
  const ChangedFile old_json = Change("data/old.json").new_mode("").code(false);
  const ChangedFile app_test =
      Change("tests/app.test.ts").uses({"config/settings.json"}).used({"data/old.json"});
  const ChangedFile fresh = Change("src/new.ts").old_mode("");
  const Shown expected{"config/settings.json tests/app.test.ts", "data/old.json", "src/new.ts"};
  CHECK(shown({settings, old_json, app_test, fresh}) == expected);
  CHECK(shown({fresh, app_test, old_json, settings}) == expected);
}

TEST_CASE("tests join a cycle only through other tests, and never merge what they import") {
  CHECK(shown({Change("app.test.ts").uses({"assets/b.png", "src/z.ts"}).used({"assets/a.png"}),
               Change("assets/a.png").code(false).binary(true).new_mode(""),
               Change("assets/b.png").code(false).binary(true).old_mode(""), Change("src/z.ts")}) ==
        Shown{"src/z.ts", "app.test.ts assets/a.png assets/b.png"});
  CHECK(shown({Change("src/run.spec.ts").uses({"db/migrations/1_users.ts"}),
               Change("db/migrations/1_users.ts").uses({"db/migrations/util.ts"}),
               Change("db/migrations/util.ts")}) ==
        Shown{"db/migrations/1_users.ts src/run.spec.ts", "db/migrations/util.ts"});
  CHECK(shown({Change("src/x.go").old_mode("").uses({"pkg/p_test.go"}),
               Change("pkg/p_test.go").uses({"src/x.go"}), Change("lib/y.go")}) ==
        Shown{"pkg/p_test.go src/x.go", "lib/y.go"});
}

TEST_CASE("a joined test waits for every file that any test in its commit waits for") {
  CHECK(shown({Change("tests/a.py").new_mode(""),
               Change("tests/a.py/h.py").old_mode("").uses({"src/b.py"}), Change("src/a.py"),
               Change("src/b.py").uses({"src/a.py"}),
               Change("tests/test_t.py").uses({"src/a.py", "tests/a.py/h.py"})}) ==
        Shown{"src/a.py", "src/b.py tests/a.py tests/a.py/h.py tests/test_t.py"});
  CHECK(shown({Change("src/a.py"), Change("src/main.py").used({"tests/h.py"}),
               Change("tests/h.py").new_mode(""),
               Change("tests/h.py/x_test.py").old_mode("").uses({"src/a.py"})}) ==
        Shown{"src/a.py", "src/main.py tests/h.py tests/h.py/x_test.py"});
  CHECK(shown({Change("src/a.py"), Change("tests/t1.py").uses({"src/a.py", "tests/t2.py"}),
               Change("tests/t2.py").uses({"tests/t1.py"}).used({"src/old.py"}),
               Change("src/old.py").new_mode(""), Change("db/migrations/1.sql").code(false)}) ==
        Shown{"src/a.py tests/t1.py tests/t2.py", "src/old.py", "db/migrations/1.sql"});
}

TEST_CASE("a deletion whose old importer is a joined test takes the latest place it imports") {
  const ChangedFile gone = Change("p/d.ts").new_mode("");
  const ChangedFile late = Change("p/c.ts").uses({"migrations/2.sql"});
  const ChangedFile user = Change("r/w.ts").uses({"p/c.ts"});
  const ChangedFile first = Change("migrations/1.sql").code(false);
  const ChangedFile second = Change("migrations/2.sql").code(false);
  CHECK(shown({gone, Change("t_test.cpp").used({"p/d.ts"}).uses({"migrations/1.sql", "p/c.ts"}),
               late, user, first, second}) ==
        Shown{"migrations/1.sql", "migrations/2.sql", "p/c.ts t_test.cpp", "p/d.ts", "r/w.ts"});
  CHECK(shown({gone, Change("t_test.cpp").used({"p/d.ts"}).uses({"p/c.ts"}), late, user, first,
               second}) ==
        Shown{"migrations/1.sql", "migrations/2.sql", "p/c.ts t_test.cpp", "p/d.ts", "r/w.ts"});
}

TEST_CASE("a test reaches through a test that joins nothing to the old importers of its files") {
  CHECK(shown({Change("src/a.py"),
               Change("tests/test_j.py").uses({"tests/h/data_test.py", "src/a.py"}),
               Change("tests/h").new_mode(""), Change("tests/h/data_test.py").old_mode(""),
               Change("db/migrations/1.py").uses({"tests/h/data_test.py"}).used({"tests/h"}),
               Change("db/migrations/2.py").used({"tests/h"})}) ==
        Shown{"src/a.py", "db/migrations/1.py tests/h tests/h/data_test.py",
              "db/migrations/2.py tests/test_j.py"});
}

TEST_CASE("a file importing a test waits for the test's files, even when one of them imports it") {
  CHECK(shown({Change("db/migrations/1.py").uses({"tests/test_t.py"}),
               Change("tests/test_t.py").uses({"db/migrations/1.py", "src/l.py"}),
               Change("src/l.py").uses({"db/migrations/3.py"}), Change("db/migrations/3.py"),
               Change("src/a.py").uses({"tests/test_t.py"})}) ==
        Shown{"db/migrations/1.py", "db/migrations/3.py", "src/l.py tests/test_t.py", "src/a.py"});
  CHECK(shown({Change("tests/p_test.go").uses({"src/x.go", "src/w.go"}),
               Change("src/x.go").uses({"tests/p_test.go"}), Change("src/w.go").uses({"src/v.go"}),
               Change("src/v.go"), Change("a/u.go")}) ==
        Shown{"src/v.go", "src/w.go", "src/x.go tests/p_test.go", "a/u.go"});
  CHECK(shown({Change("tests/t0_test.go").uses({"src/g.go", "z/y.go"}),
               Change("tests/t1_test.go").uses({"tests/t0_test.go"}),
               Change("src/g.go").uses({"tests/t1_test.go"}), Change("z/y.go"),
               Change("src/a.go")}) ==
        Shown{"z/y.go", "src/a.go", "src/g.go tests/t0_test.go tests/t1_test.go"});
  CHECK(shown({Change("src/b.go").uses({"tests/p_test.go"}), Change("src/c.go").uses({"src/b.go"}),
               Change("tests/p_test.go").uses({"src/x.go", "src/w.go"}),
               Change("src/x.go").uses({"tests/p_test.go"}), Change("src/w.go").uses({"src/v.go"}),
               Change("src/v.go")}) ==
        Shown{"src/v.go", "src/w.go", "src/x.go tests/p_test.go", "src/b.go", "src/c.go"});
  CHECK(shown({Change("src/x.py").uses({"tests/h.py/x_test.py"}).used({"tests/r.py"}),
               Change("tests/h.py").new_mode(""),
               Change("tests/h.py/x_test.py").old_mode("").uses({"src/a.py"}),
               Change("tests/r.py").new_mode("").used({"tests/h.py"}), Change("src/a.py"),
               Change("src/b.py")}) ==
        Shown{"src/a.py", "src/b.py", "src/x.py tests/h.py tests/h.py/x_test.py tests/r.py"});
  CHECK(shown({Change("src/a.py").uses({"tests/test_t.py", "db/migrations/1.py"}),
               Change("tests/test_t.py").uses({"src/a.py"}), Change("db/migrations/1.py")}) ==
        Shown{"db/migrations/1.py", "src/a.py tests/test_t.py"});
}

TEST_CASE("a file importing a joined test counts once as a dependent of the test's file") {
  CHECK(shown({Change("tests/t_test.go").uses({"src/z.go"}), Change("src/z.go"),
               Change("src/m.go").uses({"tests/t_test.go"}), Change("src/y.go"),
               Change("src/n.go").uses({"src/y.go"})}) ==
        Shown{"src/y.go", "src/z.go tests/t_test.go", "src/m.go", "src/n.go"});
}

TEST_CASE("a chain of thirty thousand tests, each importing its own file, joins those files" *
          doctest::timeout(60) * doctest::test_suite("heavy")) {
  std::vector<ChangedFile> files{Change("src/a.go")};
  Shown expected{"src/a.go"};
  for (const std::uint32_t at : std::views::iota(std::uint32_t{100001}, std::uint32_t{130001})) {
    const std::string own = "src/f" + std::to_string(at) + ".go";
    const std::string test = "tests/t" + std::to_string(at) + "_test.go";
    expected.push_back(own + " " + test);
    files.push_back(Change(own));
    files.push_back(Change(test).uses(
        {own, at == 100001 ? "src/a.go" : "tests/t" + std::to_string(at - 1) + "_test.go"}));
  }
  CHECK(shown(files) == expected);
}

TEST_CASE("a test whose import matches several files joins the one placed last") {
  CHECK(shown({Change("tests/test_m.py").tails({"u.py"}), Change("a/u.py"), Change("z/u.py"),
               Change("k.py")}) == Shown{"a/u.py", "k.py", "tests/test_m.py z/u.py"});
}

TEST_CASE("a test folder joins what its import matches outside the folder") {
  CHECK(shown({Change("tests/p").new_mode(""), Change("tests/p/a.py").tails({"b.py"}),
               Change("tests/p/b.py"), Change("lib/b.py"), Change("c.py")}) ==
        Shown{"c.py", "lib/b.py tests/p tests/p/a.py tests/p/b.py"});
}
}
