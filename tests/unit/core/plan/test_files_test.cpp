#include <doctest/doctest.h>

#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
TEST_CASE("a test nothing ties to another file stands alone, placed like any edited file") {
  CHECK(shown({Change("m/lonely_test.go"), Change("z/y.go"), Change("a/x.go")}) ==
        Shown{"a/x.go", "m/lonely_test.go", "z/y.go"});
}

TEST_CASE("a moved test is in the commit of its file, and never takes a turn of its own") {
  CHECK(shown({added("z/y_test.go").beside("c/y.go"), Change("a/k.go"), Change("z/w.go"),
               Change("c/y.go")}) == Shown{"a/k.go", "c/y.go z/y_test.go", "z/w.go"});
  CHECK(shown({Change("tests/test_a.py").beside("tests/h.py"), Change("src/b.py"),
               Change("tests/h.py").beside("src/c.py"), Change("src/c.py")}) ==
        Shown{"src/b.py", "src/c.py tests/h.py tests/test_a.py"});
}

TEST_CASE("whatever waits for a moved test waits for its file's commit") {
  CHECK(shown({deleted("src/old.py"),
               Change("tests/test_x.py").beside("src/x.py").used({"src/old.py"}),
               Change("src/x.py"), Change("zz.py"), config("db/migrations/1.sql")}) ==
        Shown{"src/x.py tests/test_x.py", "src/old.py", "zz.py", "db/migrations/1.sql"});
  CHECK(shown({Change("a/u.go").uses({"tests/p_test.go"}),
               Change("tests/p_test.go").beside("src/x.go"), Change("src/x.go").uses({"src/w.go"}),
               Change("src/w.go")}) == Shown{"src/w.go", "src/x.go tests/p_test.go", "a/u.go"});
}

TEST_CASE("a moved test that its file needs is in the file's commit, in front of the next user") {
  CHECK(shown({Change("src/a.py").uses({"tests/test_t.py", "db/migrations/1.py"}),
               Change("tests/test_t.py").beside("src/a.py"), Change("db/migrations/1.py")}) ==
        Shown{"db/migrations/1.py", "src/a.py tests/test_t.py"});
  CHECK(shown({Change("src/b.go").uses({"tests/p_test.go"}), Change("src/c.go").uses({"src/b.go"}),
               Change("tests/p_test.go").beside("src/x.go"),
               Change("src/x.go").uses({"tests/p_test.go"})}) ==
        Shown{"src/x.go tests/p_test.go", "src/b.go", "src/c.go"});
}

TEST_CASE("a deleted test goes after the files whose old versions imported it") {
  CHECK(shown({deleted("test/mock.hpp"), Change("src/main.cpp").used({"test/mock.hpp"})}) ==
        Shown{"src/main.cpp", "test/mock.hpp"});
}

TEST_CASE("the folder after a commit with a test is its non-test file's") {
  CHECK(shown({Change("b/x.ts"), Change("a/x.spec.ts").beside("b/x.ts"), Change("a/z.ts"),
               Change("b/y.ts"), Change("c/u.ts").uses({"b/x.ts"})}) ==
        Shown{"a/x.spec.ts b/x.ts", "b/y.ts", "a/z.ts", "c/u.ts"});
}

TEST_CASE("a test that joins an asset commit takes its kind away") {
  std::vector<Change> files{asset("assets/logo.png"), asset("assets/icon.png")};
  CHECK(shown(files) == Shown{"mechanical: assets/icon.png assets/logo.png"});
  files.push_back(Change("assets/logo.test.ts").beside("assets/logo.png"));
  CHECK(shown(files) == Shown{"assets/icon.png assets/logo.png assets/logo.test.ts"});
}

TEST_CASE("each naming convention is recognized, and so is a test folder") {
  for (const std::string path : {"card-fonts.spec.ts", "a/x.test.ts", "x_test.go", "test_card.py",
                                 "a/test_x.py", "a/x_test.py", "x_test.cpp", "card.test.cpp",
                                 "tests/x.cpp", "a/tests/x.cpp", "test/x.go", "a/test/b/x.go"}) {
    CAPTURE(path);
    CHECK(plan_detail::is_test(Change(path)));
  }
  for (const std::string path :
       {"xspec.ts", "latest.ts", "xtest.go", "xtest.py", "xtest.cpp", "testing.py", "test_happy",
        "test_x.ts", "x.spec.py", "unittests/x.cpp", "testsuite/x.cpp", "latest/x.cpp",
        "testing/x.cpp", "test_dir/x.py", "tests/migrations/x_test.py"}) {
    CAPTURE(path);
    CHECK_FALSE(plan_detail::is_test(Change(path)));
  }
  for (const std::string extension : {"tsx", "mts", "cts", "js", "jsx", "mjs", "cjs"}) {
    CAPTURE(extension);
    CHECK(plan_detail::is_test(Change("a/card.test." + extension)));
    CHECK(plan_detail::is_test(Change("card.spec." + extension)));
    CHECK_FALSE(plan_detail::is_test(Change("latest." + extension)));
    CHECK_FALSE(plan_detail::is_test(Change("xspec." + extension)));
  }
  CHECK_FALSE(plan_detail::is_test(Change("src/helpers.cpp").from("test/helpers.cpp")));
}

TEST_CASE("data, images and links under tests/ are no tests") {
  CHECK_FALSE(plan_detail::is_test(config("tests/data.json")));
  CHECK_FALSE(plan_detail::is_test(asset("tests/logo.png")));
  CHECK_FALSE(plan_detail::is_test(Change("tests/x_test.py").binary(true)));
  CHECK_FALSE(plan_detail::is_test(Change("tests/x_test.py").link(true)));
}

TEST_CASE("a test that shares a path with a non-test file stays in that file's commit") {
  CHECK(shown({added("tests/x_test.py").uses({"src/a.py"}), deleted("tests"),
               Change("src/a.py")}) == Shown{"src/a.py", "tests tests/x_test.py"});
  CHECK(shown({added("tests/q/b.py").uses({"src/x.py"}), deleted("tests/q"),
               Change("tests/q/r.py").from("tests/p/r.py"), deleted("tests/p"),
               config("tests/p/data.json").old_mode(""), Change("src/x.py")}) ==
        Shown{"src/x.py", "tests/p tests/p/data.json tests/q tests/q/b.py tests/q/r.py"});
  CHECK(shown({deleted("tests/a.py"), added("tests/a.py/x_test.py").beside("src/x.py"),
               Change("src/x.py")}) == Shown{"src/x.py tests/a.py tests/a.py/x_test.py"});
}

TEST_CASE("a file that needs a moved test counts once as a dependent of the test's file") {
  CHECK(shown({Change("tests/t_test.go").beside("src/z.go"), Change("src/z.go"),
               Change("src/m.go").uses({"tests/t_test.go", "src/z.go"}), Change("src/y.go"),
               Change("src/n.go").uses({"src/y.go"})}) ==
        Shown{"src/y.go", "src/z.go tests/t_test.go", "src/m.go", "src/n.go"});
}

TEST_CASE("a chain of thirty thousand moved tests, each beside the one before it, is one commit" *
          doctest::timeout(60) * doctest::test_suite("heavy")) {
  std::vector<Change> files{Change("src/a.go")};
  std::string before = "src/a.go";
  std::string expected = before;
  for (const std::uint32_t at : std::views::iota(std::uint32_t{100001}, std::uint32_t{130001})) {
    const std::string test = "tests/t" + std::to_string(at) + "_test.go";
    files.push_back(Change(test).beside(before));
    expected += " " + test;
    before = test;
  }
  CHECK(shown(files) == Shown{expected});
}
}
