#include <doctest/doctest.h>

#include <cstdint>
#include <ranges>
#include <set>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/test_files.hpp"

namespace pickygit {
namespace {
using Marks = std::set<std::string>;
using Words = std::vector<std::string>;
}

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

TEST_CASE("a name is split at signs and where capitals begin, in lower case") {
  CHECK(name_words("HttpTest_file-2b") == Words{"http", "test", "file", "2b"});
  CHECK(name_words("aB AB A a9Z0") == Words{"a", "b", "ab", "a", "a9", "z0"});
  CHECK(name_words("az`AZ{09@b[d/e:f") == Words{"az", "az", "09", "b", "d", "e", "f"});
  CHECK(name_words("caf\xC3\xA9"
                   "Bar\x7F\x80") == Words{"caf\xC3\xA9", "bar", "\x80"});
  CHECK(name_words("") == Words{});
}

TEST_CASE("the last of some capitals begins the next word where a small letter follows it") {
  CHECK(name_words("JSONTest UInt128 uint128") == Words{"json", "test", "u", "int128", "uint128"});
  CHECK(name_words("HTTPServerTest MD5 SHA256Test") ==
        Words{"http", "server", "test", "md5", "sha256", "test"});
  CHECK(name_words("ABa CDz EF9 GH`") == Words{"a", "ba", "c", "dz", "ef9", "gh"});
}

TEST_CASE("a path is a test's when a word of it is a mark, whatever its ending") {
  const Marks marks{"test", "tests"};
  for (const std::string path :
       {"x_test.go", "test_card.py", "a/x.test.ts", "a/tests/x.zig", "test/b/x.go",
        "FooTests.swift", "src/HttpTest.java", "test_happy", "a/test-data/x.json", "tests"}) {
    CAPTURE(path);
    CHECK(names_test(path, marks));
  }
  for (const std::string path : {"latest.ts", "xtest.go", "testing.py", "attest/x.rs", "x.test",
                                 "testsuite/x.cpp", "card.spec.ts", "a.b/x.tests"}) {
    CAPTURE(path);
    CHECK_FALSE(names_test(path, marks));
  }
  CHECK(name_without("tests/user_cart_test.zig", marks) == Words{"user", "cart"});
  CHECK(name_without("tests/test.zig", marks) == Words{});
}

TEST_CASE("the mark of tests is learned where fewer than three files say test") {
  Words paths{"lib/a.rb",       "lib/b.rb",       "lib/c.rb",    "spec/a_spec.rb",
              "spec/b_spec.rb", "spec/c_spec.rb", "test/one.sh", "test/two.sh"};
  CHECK(test_marks(paths) == Marks{"spec", "test", "tests"});
  paths.push_back("test/three.sh");
  CHECK(test_marks(paths) == Marks{"test", "tests"});
  CHECK(test_marks(Words{}) == Marks{"test", "tests"});
}

TEST_CASE("a mark ends three names in one folder that holds it, and the rest of each is a name") {
  const Marks english{"test", "tests"};
  CHECK(test_marks(Words{"lib/a.rb", "lib/b.rb", "lib/c.rb", "spec/a_spec.rb", "spec/b_spec.rb",
                         "spec/d_spec.rb"}) == english);
  CHECK(test_marks(Words{"src/app.rs", "src/arg.rs", "src/lib.rs", "docs/app.rs/app.rs.html",
                         "docs/arg.rs/arg.rs.html", "docs/lib.rs/lib.rs.html"}) == english);
  CHECK(test_marks(Words{"lib/_.js", "spec/spec.js", "spec/spec.ts", "spec/spec.md"}) == english);
  const Words async{"lib/a.cs",       "lib/b.cs",       "lib/c.cs",       "lib/d.cs",
                    "lib/a_async.cs", "lib/b_async.cs", "lib/c_async.cs", "lib/d_async.cs"};
  CHECK(test_marks(async) == english);
  Words both = async;
  both.insert(both.end(), {"checks/a_checks.cs", "checks/b_checks.cs", "checks/c_checks.cs"});
  CHECK(test_marks(both) == Marks{"checks", "test", "tests"});
  both.insert(both.end(), {"zeta/a_zeta.cs", "zeta/b_zeta.cs", "zeta/c_zeta.cs"});
  CHECK(test_marks(both) == Marks{"test", "tests", "zeta"});
  both.push_back("checks/d_checks.cs");
  CHECK(test_marks(both) == Marks{"checks", "test", "tests"});
}

TEST_CASE("a test goes with the one changed file that has its name, in any language") {
  const auto file = [](const std::string& path) { return Change(path).named(); };
  CHECK(shown({file("lib/parser.zig"), file("test/parser_test.zig"), file("test/ParserTest.zig"),
               file("lib/lexer.zig")}) ==
        Shown{"lib/lexer.zig", "lib/parser.zig test/ParserTest.zig test/parser_test.zig"});
  CHECK(shown({file("lib/parser.zig"), file("old/parser.zig"), file("test/parser_test.zig")}) ==
        Shown{"lib/parser.zig", "old/parser.zig", "test/parser_test.zig"});
  CHECK(shown({file("src/check/JSONTest.java"), file("src/main/JSON.java"),
               file("src/main/Parser.java")}) ==
        Shown{"src/check/JSONTest.java src/main/JSON.java", "src/main/Parser.java"});
  CHECK(shown({file("lib/UInt128.java"), file("lib/uint128.go"), file("lib/uint128_test.go")}) ==
        Shown{"lib/UInt128.java", "lib/uint128.go lib/uint128_test.go"});
  CHECK(shown({file("lib/_.zig"), file("test/test.zig")}) == Shown{"lib/_.zig", "test/test.zig"});
  CHECK(shown({file("test/parser_test.zig"), file("test/parser_tests.zig")}) ==
        Shown{"test/parser_test.zig", "test/parser_tests.zig"});
}

TEST_CASE("a test and its file go with one of the groups they share words with, not with both") {
  const auto said = [](const std::string& path, const std::string& words) {
    return Change(path).named().hunk(1, 1, {"+" + words});
  };
  CHECK(shown({said("check/a.zig", "popup only1"), said("check/b.zig", "popup only2"),
               said("check/c.zig", "popup only3"), said("lib/f.zig", "parser only4"),
               said("lib/g.zig", "parser only5"), said("lib/h.zig", "parser only6"),
               said("lib/z.zig", "parser only7"), said("check/z_test.zig", "popup only8")}) ==
        Shown{"check/a.zig check/b.zig check/c.zig check/z_test.zig lib/z.zig",
              "lib/f.zig lib/g.zig lib/h.zig"});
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
