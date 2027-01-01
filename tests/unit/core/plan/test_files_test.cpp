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

TEST_CASE("a deleted test goes after the files whose old versions imported it") {
  CHECK(shown({deleted("test/mock.hpp"), Change("src/main.cpp").used({"test/mock.hpp"})}) ==
        Shown{"src/main.cpp", "test/mock.hpp"});
  CHECK(
      shown(
          {added("src/a.py"), Change("src/b.py"), deleted("tests/helpers.py"),
           added("tests/helpers.py/test_x.py").uses({"src/a.py"}),
           Change("tests/test_b.py").uses({"src/b.py"}).used({"tests/helpers.py", "src/b.py"})}) ==
      Shown{"src/a.py", "src/b.py tests/helpers.py tests/helpers.py/test_x.py tests/test_b.py"});
}

TEST_CASE("the folder after a commit with a test is its non-test file's") {
  CHECK(shown({Change("b/x.ts"), Change("a/x.spec.ts").uses({"b/x.ts"}), Change("a/z.ts"),
               Change("b/y.ts"), Change("c/u.ts").uses({"b/x.ts"})}) ==
        Shown{"a/x.spec.ts b/x.ts", "b/y.ts", "a/z.ts", "c/u.ts"});
}

TEST_CASE("a test that joins an asset commit takes its kind away") {
  std::vector<ChangedFile> files{asset("assets/logo.png"), asset("assets/icon.png")};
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
        "test_x.ts", "x.spec.py", "unittests/x.cpp", "testsuite/x.cpp", "latest/x.cpp",
        "testing/x.cpp", "test_dir/x.py", "tests/migrations/x_test.py"}) {
    CAPTURE(path);
    CHECK_FALSE(joins(path));
  }
  for (const std::string extension : {"tsx", "mts", "cts", "js", "jsx", "mjs", "cjs"}) {
    CAPTURE(extension);
    CHECK(joins("a/card.test." + extension));
    CHECK(joins("card.spec." + extension));
    CHECK_FALSE(joins("latest." + extension));
    CHECK_FALSE(joins("xspec." + extension));
  }
  CHECK(shown({Change("src/helpers.cpp").from("test/helpers.cpp").uses({"src/core.cpp"}),
               Change("src/core.cpp")}) == Shown{"src/core.cpp", "src/helpers.cpp"});
}

TEST_CASE("a test that shares a path with a non-test file stays in that file's commit") {
  CHECK(shown({added("tests/x_test.py").uses({"src/a.py"}), deleted("tests"),
               Change("src/a.py")}) == Shown{"src/a.py", "tests tests/x_test.py"});
  CHECK(shown({added("tests/q/b.py").uses({"src/x.py"}), deleted("tests/q"),
               Change("tests/q/r.py").from("tests/p/r.py"), deleted("tests/p"),
               config("tests/p/data.json").old_mode(""), Change("src/x.py")}) ==
        Shown{"src/x.py", "tests/p tests/p/data.json tests/q tests/q/b.py tests/q/r.py"});
}
}
