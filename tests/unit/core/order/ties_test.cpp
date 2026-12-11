#include <doctest/doctest.h>

#include "changes.hpp"

namespace pickygit {
TEST_CASE("the next commit stays in the folder of the commit before it") {
  CHECK(shown({Change("a/main.cpp"), Change("z/use.cpp").uses({"z/lib.hpp"}),
               Change("z/lib.hpp")}) == Shown{"z/lib.hpp", "z/use.cpp", "a/main.cpp"});
  CHECK(shown({Change("y.cpp"), Change("a/x.cpp")}) == Shown{"a/x.cpp", "y.cpp"});
  CHECK(shown({Change("z/lib.hpp"), Change("z/use.cpp").uses({"a/dep.hpp"}),
               Change("a/dep.hpp").uses({"z/lib.hpp"})}) ==
        Shown{"z/lib.hpp", "a/dep.hpp", "z/use.cpp"});
  CHECK(shown({Change("a/c.json").code(false), Change("a/m.py"), Change("b/d.json").code(false)}) ==
        Shown{"a/c.json", "b/d.json", "a/m.py"});
}

TEST_CASE("more dependents go first, counted through every later import") {
  CHECK(shown({Change("a/x.cpp"), Change("b/y.cpp"), Change("c/u.cpp").uses({"b/y.cpp"})}) ==
        Shown{"b/y.cpp", "a/x.cpp", "c/u.cpp"});
  CHECK(shown({Change("m/a.hpp"), Change("m/b.cpp").uses({"m/a.hpp"}),
               Change("z/c.cpp").uses({"m/a.hpp"}), Change("x/d.hpp"),
               Change("x/e.cpp").uses({"x/d.hpp"})}) ==
        Shown{"m/a.hpp", "m/b.cpp", "x/d.hpp", "x/e.cpp", "z/c.cpp"});
  CHECK(shown({Change("p/wide.hpp"), Change("u/1.cpp").uses({"p/wide.hpp"}),
               Change("v/2.cpp").uses({"p/wide.hpp"}), Change("q/deep.hpp"),
               Change("r/mid.hpp").uses({"q/deep.hpp"}), Change("s/top.cpp").uses({"r/mid.hpp"}),
               Change("t/more.cpp").uses({"s/top.cpp"})}) ==
        Shown{"q/deep.hpp", "p/wide.hpp", "r/mid.hpp", "s/top.cpp", "t/more.cpp", "u/1.cpp",
              "v/2.cpp"});
}

TEST_CASE("a cycle counts once as a dependent, and never as its own") {
  CHECK(shown({Change("a/x.hpp"), Change("c/p.cpp").uses({"a/x.hpp", "c/q.cpp"}),
               Change("c/q.cpp").uses({"c/p.cpp"}), Change("b/y.hpp"),
               Change("d/1.cpp").uses({"b/y.hpp"}), Change("d/2.cpp").uses({"b/y.hpp"})}) ==
        Shown{"b/y.hpp", "a/x.hpp", "c/p.cpp c/q.cpp", "d/1.cpp", "d/2.cpp"});
  CHECK(shown({Change("m/p.cpp").uses({"m/q.cpp"}), Change("m/q.cpp").uses({"m/p.cpp"}),
               Change("a/x.cpp")}) == Shown{"a/x.cpp", "m/p.cpp m/q.cpp"});
}

TEST_CASE("new files go before edits") {
  CHECK(shown({Change("a/old.cpp"), Change("b/new.cpp").old_mode("")}) ==
        Shown{"b/new.cpp", "a/old.cpp"});
  CHECK(shown({Change("a/old.cpp"), Change("b/new.cpp").old_mode(""),
               Change("c/use.cpp").uses({"a/old.cpp"})}) ==
        Shown{"a/old.cpp", "b/new.cpp", "c/use.cpp"});
  CHECK(shown({Change("a/base.hpp"), Change("b/new.cpp").old_mode(""), Change("a/edit.cpp"),
               Change("c/use.cpp").uses({"a/base.hpp"})}) ==
        Shown{"a/base.hpp", "a/edit.cpp", "b/new.cpp", "c/use.cpp"});
}

TEST_CASE("a commit is new only when all its files are new") {
  CHECK(shown({Change("a/p.cpp").old_mode("").uses({"a/q.cpp"}),
               Change("a/q.cpp").uses({"a/p.cpp"}), Change("b/n.cpp").old_mode("")}) ==
        Shown{"b/n.cpp", "a/p.cpp a/q.cpp"});
  CHECK(shown({Change("a/q.cpp").uses({"a/p.cpp"}),
               Change("a/p.cpp").old_mode("").uses({"a/q.cpp"}), Change("b/n.cpp").old_mode("")}) ==
        Shown{"b/n.cpp", "a/p.cpp a/q.cpp"});
  CHECK(shown({Change("a/x.cpp"), Change("m/p.cpp").old_mode("").uses({"m/q.cpp"}),
               Change("m/q.cpp").old_mode("").uses({"m/p.cpp"})}) ==
        Shown{"m/p.cpp m/q.cpp", "a/x.cpp"});
  CHECK(shown({Change("b/n.cpp").old_mode(""), Change("a/gone.cpp").new_mode(""),
               Change("a/moved.cpp").from("c/moved.cpp").old_mode("").new_mode("")}) ==
        Shown{"b/n.cpp", "a/gone.cpp", "a/moved.cpp"});
}

TEST_CASE("assets and config are ordered among themselves by the same tie-breaks") {
  CHECK(shown({Change("a/c.json").code(false), Change("b/d.json").code(false),
               Change("b/z.json").code(false),
               Change("n/i.png").old_mode("").code(false).binary(true),
               Change("x/u.ts").uses({"b/d.json"})}) ==
        Shown{"b/d.json", "b/z.json", "mechanical: n/i.png", "a/c.json", "x/u.ts"});
}

TEST_CASE("the folder after a cycle across two folders is that of its first file") {
  CHECK(shown({Change("b/one.cpp").uses({"a/two.cpp"}), Change("a/two.cpp").uses({"b/one.cpp"}),
               Change("c/use.cpp").uses({"b/one.cpp"}), Change("b/0.cpp"), Change("a/9.cpp")}) ==
        Shown{"a/two.cpp b/one.cpp", "a/9.cpp", "b/0.cpp", "c/use.cpp"});
}

TEST_CASE("migrations keep their file-name order whatever the tie-breaks say") {
  CHECK(shown({Change("a/migrations/2_b.py").old_mode(""), Change("x/migrations/1_a.py"),
               Change("x/migrations/3_c.py")}) ==
        Shown{"x/migrations/1_a.py", "a/migrations/2_b.py", "x/migrations/3_c.py"});
}

TEST_CASE("commits after the migrations take the tie-breaks, and the migrations do not") {
  CHECK(shown({Change("db/migrations/1.py").used({"a/1.json", "a/b/2.json", "a/c.json"}),
               Change("a/1.json").code(false).new_mode(""),
               Change("a/b/2.json").code(false).new_mode(""),
               Change("a/c.json").code(false).new_mode("")}) ==
        Shown{"db/migrations/1.py", "a/1.json", "a/c.json", "a/b/2.json"});
  CHECK(shown({Change("db/migrations/1.py").new_mode(""), Change("y.py").uses({"z.py"}),
               Change("a.py").used({"db/migrations/1.py"}).uses({"db/migrations/2.py"}),
               Change("z.py").uses({"a.py"}), Change("db/migrations/2.py")}) ==
        Shown{"db/migrations/2.py", "a.py", "db/migrations/1.py", "z.py", "y.py"});
}

TEST_CASE("the folder after a commit with tests is that of its first non-test file") {
  CHECK(
      shown({Change("src/a.py").uses({"lib/s_test.py"}),
             Change("lib/s_test.py").uses({"tests/h.py"}), Change("tests/h.py").uses({"src/a.py"}),
             Change("z/k.py").uses({"src/a.py"}), Change("src/b.py"), Change("lib/c.py")}) ==
      Shown{"lib/s_test.py src/a.py tests/h.py", "src/b.py", "lib/c.py", "z/k.py"});
  CHECK(
      shown({Change("x_test.go").new_mode(""), Change("x_test.go/b.go").old_mode(""),
             Change("z.go").uses({"x_test.go/b.go"}), Change("a/k.go").uses({"x_test.go/b.go"})}) ==
      Shown{"x_test.go x_test.go/b.go", "a/k.go", "z.go"});
}

TEST_CASE(
    "the folder after a commit of tests only is that of its first test that did not join it") {
  CHECK(shown({Change("m/z.go"), Change("b/y.go"), Change("m/lonely_test.go").old_mode("")}) ==
        Shown{"m/lonely_test.go", "m/z.go", "b/y.go"});
  CHECK(shown({Change("b/y.go"), Change("b/t2_test.go").old_mode("").uses({"a/t1_test.go"}),
               Change("a/x.go"), Change("a/t1_test.go").old_mode("").uses({"b/t2_test.go"})}) ==
        Shown{"a/t1_test.go b/t2_test.go", "a/x.go", "b/y.go"});
  CHECK(shown({Change("z/lonely_test.go").old_mode(""),
               Change("a/j_test.go").uses({"z/lonely_test.go"}), Change("a/k.go"),
               Change("z/k.go")}) == Shown{"a/j_test.go z/lonely_test.go", "z/k.go", "a/k.go"});
}
}
