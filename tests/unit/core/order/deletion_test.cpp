#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
Import either(const std::string& path, const std::string& other) {
  return {Candidate{.match = Match::path, .text = path},
          Candidate{.match = Match::path, .text = other}};
}
}

TEST_CASE("a deletion comes after the edited file that used to import it") {
  const std::vector<ChangedFile> files{Change("a/util.hpp").new_mode("").hunk(1, 0),
                                       Change("b/main.cpp").used({"a/util.hpp"}).hunk(1, 2)};
  CHECK(plan(files) == Plan{.commits = {{.files = {1}}, {.files = {0}}}, .hunk_commit = {1, 0}});
  CHECK(shown({Change("b/main.cpp").used({"a/util.hpp"}), Change("a/util.hpp").new_mode("")}) ==
        Shown{"b/main.cpp", "a/util.hpp"});
  CHECK(shown({Change("z/util.hpp").new_mode(""), Change("b/main.cpp").used({"z/util.hpp"})}) ==
        Shown{"b/main.cpp", "z/util.hpp"});
}

TEST_CASE("a deletion comes after every file whose old version imported it") {
  CHECK(shown({Change("a/gone.hpp").new_mode(""), Change("z.cpp").used({"a/gone.hpp"}),
               Change("c.cpp").used({"a/gone.hpp"})}) == Shown{"c.cpp", "z.cpp", "a/gone.hpp"});
  CHECK(shown({Change("b/gone.hpp").new_mode("").used({"a/also.hpp"}),
               Change("a/also.hpp").new_mode(""), Change("c.cpp")}) ==
        Shown{"b/gone.hpp", "a/also.hpp", "c.cpp"});
  CHECK(shown({Change("a.cpp").new_mode("").used({"b.cpp"}),
               Change("b.cpp").new_mode("").used({"a.cpp"}), Change("0.cpp")}) ==
        Shown{"0.cpp", "a.cpp b.cpp"});
}

TEST_CASE("a deletion nobody imported takes its rule 4 place") {
  CHECK(shown({Change("d.cpp"), Change("c.hpp").new_mode(""), Change("b.cpp")}) ==
        Shown{"b.cpp", "c.hpp", "d.cpp"});
  CHECK(shown({Change("a/keep.hpp"), Change("z.cpp").used({"a/keep.hpp"})}) ==
        Shown{"a/keep.hpp", "z.cpp"});
}

TEST_CASE("an old import is matched against the files as they were before the change") {
  ChangedFile user = Change("b/y.ts");
  user.old_imports = {either("c/x.ts", "b/x.tsx")};
  CHECK(shown({Change("b/x.tsx").new_mode(""), Change("c/x.ts").old_mode(""), user}) ==
        Shown{"b/y.ts", "b/x.tsx", "c/x.ts"});
  user = Change("c/use.cpp");
  user.old_imports = {either("a/keep.hpp", "b/gone.hpp")};
  CHECK(shown({Change("b/gone.hpp").new_mode(""), Change("a/keep.hpp"), user}) ==
        Shown{"a/keep.hpp", "b/gone.hpp", "c/use.cpp"});
  user.old_imports = {either("a/r.hpp", "b/gone.hpp")};
  CHECK(shown({Change("z/r.hpp").from("a/r.hpp").old_mode("").new_mode(""),
               Change("b/gone.hpp").new_mode(""), user}) ==
        Shown{"b/gone.hpp", "c/use.cpp", "z/r.hpp"});
}

TEST_CASE("a deleted config or asset file goes after the files whose old versions imported it") {
  CHECK(shown({Change("b.ts").used({"z.json"}), Change("z.json").code(false).new_mode("")}) ==
        Shown{"b.ts", "z.json"});
  CHECK(shown({Change("a/app.ts").used({"z/data.json"}),
               Change("z/data.json").code(false).new_mode(""), Change("a/b.ts")}) ==
        Shown{"a/app.ts", "a/b.ts", "z/data.json"});
  CHECK(shown({Change("src/app.ts").used({"img/logo.png"}),
               Change("img/logo.png").code(false).binary(true).new_mode(""), Change("z.ts")}) ==
        Shown{"src/app.ts", "mechanical: img/logo.png", "z.ts"});
  CHECK(shown({Change("img/new.png").code(false).binary(true),
               Change("img/old.png").code(false).binary(true).new_mode(""),
               Change("src/app.ts").used({"img/old.png"})}) ==
        Shown{"src/app.ts", "mechanical: img/new.png img/old.png"});
  CHECK(shown({Change("img/new.png").code(false).binary(true),
               Change("img/old.png").code(false).binary(true).new_mode(""),
               Change("a/app.ts").used({"img/old.png"}), Change("b.ts")}) ==
        Shown{"a/app.ts", "b.ts", "mechanical: img/new.png img/old.png"});
  CHECK(shown({Change("db/migrations/1.py").used({"conf/old.json"}),
               Change("conf/old.json").code(false).new_mode(""), Change("a.py")}) ==
        Shown{"a.py", "db/migrations/1.py", "conf/old.json"});
}

TEST_CASE("a deleted config or asset file stays at the front, after its old importers there") {
  CHECK(shown({Change("a.cpp"), Change("z.json").code(false).new_mode("")}) ==
        Shown{"z.json", "a.cpp"});
  CHECK(shown({Change("assets/old.png").code(false).binary(true).new_mode(""),
               Change("assets/new.png").code(false).binary(true).old_mode(""), Change("app.ts")}) ==
        Shown{"mechanical: assets/new.png assets/old.png", "app.ts"});
  CHECK(
      shown({Change("src/conf.json").from("src/conf.ts").code(false).used({"src/data.json"}),
             Change("src/data.json").new_mode("").code(false), Change("src/a.ts").old_mode("")}) ==
      Shown{"src/conf.json", "src/data.json", "src/a.ts"});
  CHECK(shown({Change("a/data.json").code(false).new_mode(""),
               Change("z/conf.json").from("z/conf.ts").code(false).used({"a/data.json"}),
               Change("b.ts")}) == Shown{"z/conf.json", "a/data.json", "b.ts"});
  CHECK(shown({Change("c/old/x.json").code(false).old_mode(""),
               Change("c/old").code(false).new_mode(""),
               Change("z/conf.json").from("z/conf.ts").code(false).used({"c/old"}),
               Change("c/keep.json").code(false), Change("m1.ts").uses({"c/keep.json"}),
               Change("m2.ts").uses({"c/keep.json"})}) ==
        Shown{"c/keep.json", "z/conf.json", "c/old c/old/x.json", "m1.ts", "m2.ts"});
}

TEST_CASE("a deleted file goes after an old importer that is itself deleted") {
  CHECK(shown({Change("img/logo.png").code(false).binary(true).new_mode(""),
               Change("src/old.py").new_mode("").used({"img/logo.png"}),
               Change("db/migrations/1.py").used({"src/old.py", "z/old.py"}),
               Change("z/old.py").new_mode(""), Change("a.py")}) ==
        Shown{"a.py", "db/migrations/1.py", "src/old.py", "mechanical: img/logo.png", "z/old.py"});
  CHECK(shown({Change("a/x.json").code(false).new_mode(""),
               Change("b/y.json").code(false).new_mode("").used({"a/x.json"}),
               Change("c/z.json").from("c/z.ts").code(false).used({"b/y.json"}), Change("m.ts")}) ==
        Shown{"c/z.json", "b/y.json", "a/x.json", "m.ts"});
}

TEST_CASE("a deleted migration stays among the migrations, after its old importers") {
  const ChangedFile late = Change("a.py").used({"db/migrations/1.py"}).uses({"db/migrations/2.py"});
  CHECK(shown({Change("db/migrations/1.py").new_mode(""), late, Change("db/migrations/2.py")}) ==
        Shown{"db/migrations/2.py", "a.py", "db/migrations/1.py"});
  CHECK(shown({Change("db/migrations/1.py").new_mode(""),
               Change("db/migrations/2.py").used({"db/migrations/1.py"}),
               Change("db/migrations/3.py"), Change("a.py")}) ==
        Shown{"a.py", "db/migrations/2.py", "db/migrations/1.py", "db/migrations/3.py"});
  CHECK(
      shown({Change("a/helper.py").new_mode(""), Change("db/migrations/1.py").used({"a/helper.py"}),
             Change("db/migrations/2.py"), Change("z.py")}) ==
      Shown{"z.py", "db/migrations/1.py", "db/migrations/2.py", "a/helper.py"});
  CHECK(shown({Change("db/migrations").code(false).old_mode(""),
               Change("db/migrations/1.sql").code(false).new_mode(""),
               Change("x.ts").used({"db/migrations/1.sql"}).uses({"z/migrations/2.sql"}),
               Change("z/migrations/2.sql").code(false)}) ==
        Shown{"z/migrations/2.sql", "x.ts", "db/migrations/1.sql db/migrations"});
}

TEST_CASE("a deleted file's commit takes the latest of its own and its old importers' places") {
  CHECK(
      shown({Change("db/migrations/1.py").new_mode(""), Change("x.py").used({"db/migrations/1.py"}),
             Change("db/migrations/0.py"), Change("db/migrations/2.py"), Change("y.py")}) ==
      Shown{"x.py", "y.py", "db/migrations/0.py", "db/migrations/1.py", "db/migrations/2.py"});
  CHECK(shown({Change("z/k.json").code(false).new_mode(""), Change("src/c.ts").used({"z/k.json"}),
               Change("cfg/x.json").from("cfg/x.ts").code(false).used({"z/k.json"}),
               Change("src/d.ts")}) == Shown{"cfg/x.json", "src/c.ts", "src/d.ts", "z/k.json"});
  CHECK(shown({Change("a/u").code(false).new_mode(""),
               Change("a/u/x.ts").from("c/x.ts").used({"z/data.json"}),
               Change("z/data.json").code(false).new_mode(""), Change("b/m.ts")}) ==
        Shown{"a/u a/u/x.ts", "b/m.ts", "z/data.json"});
  CHECK(shown({Change("z/a.png").code(false).binary(true).new_mode(""),
               Change("z/b.png").code(false).binary(true).new_mode(""),
               Change("src/app.ts").used({"z/a.png"}), Change("x.ts")}) ==
        Shown{"src/app.ts", "x.ts", "mechanical: z/a.png z/b.png"});
}

TEST_CASE("after the migrations, rule 3 and paths order the other commits, not their own places") {
  CHECK(shown({Change("c.ts").new_mode(""), Change("db/migrations/1.py").used({"c.ts"}),
               Change("db/migrations/2.py"), Change("z.ts").uses({"db/migrations/2.py"})}) ==
        Shown{"db/migrations/1.py", "db/migrations/2.py", "c.ts", "z.ts"});
  CHECK(shown({Change("lib").code(false).new_mode(""), Change("lib/x.ts").old_mode(""),
               Change("db/migrations/1.py").used({"lib", "z.json"}),
               Change("z.json").code(false).new_mode(""), Change("a.ts").uses({"lib/x.ts"})}) ==
        Shown{"db/migrations/1.py", "lib lib/x.ts", "a.ts", "z.json"});
}

TEST_CASE("a commit that a deletion moves still waits for what its code imports") {
  CHECK(shown({Change("lib").code(false).new_mode(""),
               Change("lib/x.ts").old_mode("").uses({"a/l.ts"}),
               Change("a/l.ts").uses({"db/migrations/2.py"}),
               Change("db/migrations/1.py").used({"lib"}), Change("db/migrations/2.py")}) ==
        Shown{"db/migrations/1.py", "db/migrations/2.py", "a/l.ts", "lib lib/x.ts"});
  CHECK(
      shown({Change("lib").code(false).new_mode(""),
             Change("lib/x.ts").old_mode("").uses({"m/y.ts"}), Change("m").code(false).new_mode(""),
             Change("m/y.ts").old_mode(""), Change("db/migrations/1.py").used({"lib", "m"})}) ==
      Shown{"db/migrations/1.py", "m m/y.ts", "lib lib/x.ts"});
  CHECK(shown({Change("img/old.png").code(false).binary(true).new_mode(""),
               Change("img/conf.json").code(false),
               Change("src/h.ts").uses({"img/conf.json", "src/late.ts"}).used({"img/old.png"}),
               Change("src/late.ts").uses({"db/migrations/2.py"}),
               Change("db/migrations/1.py").used({"img/old.png"}), Change("db/migrations/2.py")}) ==
        Shown{"db/migrations/1.py", "db/migrations/2.py", "src/late.ts",
              "img/conf.json img/old.png src/h.ts"});
}

TEST_CASE("a commit whose only migrations are deleted waits for what its code imports") {
  CHECK(shown({Change("db/migrations/1.py").new_mode("").used({"p"}),
               Change("p").code(false).new_mode(""),
               Change("p/x.ts").old_mode("").uses({"db/migrations/3.py"}),
               Change("b.ts").uses({"p/x.ts"}).used({"db/migrations/1.py"}),
               Change("db/migrations/3.py")}) ==
        Shown{"db/migrations/3.py", "db/migrations/1.py b.ts p p/x.ts"});
  CHECK(shown({Change("a.ts"), Change("cfg/x.json").code(false).uses({"a.ts"}),
               Change("db/migrations/1.py").new_mode("").used({"p"}),
               Change("p").code(false).new_mode(""),
               Change("p/x.ts").old_mode("").uses({"db/migrations/3.py"}),
               Change("b.ts").uses({"p/x.ts"}).used({"db/migrations/1.py"}),
               Change("db/migrations/3.py")}) ==
        Shown{"cfg/x.json", "a.ts", "db/migrations/3.py", "db/migrations/1.py b.ts p p/x.ts"});
}

TEST_CASE("a migration keeps its base-name order when a deletion moves what it imports after it") {
  CHECK(shown({Change("fixtures/logo.png").code(false).binary(true),
               Change("fixtures/seed.json").code(false),
               Change("fixtures/old_seed.json").code(false).new_mode(""),
               Change("migrations/1.ts").uses({"fixtures/seed.json"}),
               Change("migrations/2.ts").used({"fixtures/old_seed.json"}), Change("a.ts")}) ==
        Shown{"a.ts", "migrations/1.ts", "migrations/2.ts",
              "mechanical: fixtures/logo.png fixtures/old_seed.json fixtures/seed.json"});
}

TEST_CASE(
    "a commit with a migration that still runs keeps base-name order when it deletes a file") {
  CHECK(
      shown(
          {Change("fixtures/logo.png").code(false).binary(true),
           Change("fixtures/seed.json").code(false),
           Change("fixtures/old_seed.json").code(false).new_mode(""),
           Change("migrations/1.ts").uses({"fixtures/seed.json"}).used({"fixtures/old_seed.json"}),
           Change("migrations/2.ts").used({"fixtures/old_seed.json"})}) ==
      Shown{"migrations/1.ts fixtures/logo.png fixtures/old_seed.json fixtures/seed.json",
            "migrations/2.ts"});
  CHECK(shown({Change("fixtures/logo.png").code(false).binary(true),
               Change("fixtures/seed.json").code(false),
               Change("fixtures/old_seed.json").code(false).new_mode(""),
               Change("migrations/1.ts")
                   .from("migrations/0.ts")
                   .old_mode("")
                   .new_mode("")
                   .uses({"fixtures/seed.json"})
                   .used({"fixtures/old_seed.json"}),
               Change("migrations/2.ts").used({"fixtures/old_seed.json"})}) ==
        Shown{"migrations/1.ts fixtures/logo.png fixtures/old_seed.json fixtures/seed.json",
              "migrations/2.ts"});
}

TEST_CASE("a pure rename is an edit, never a deletion") {
  CHECK(
      shown({Change("z/r.py").from("a/r.py").old_mode("").new_mode("").uses({"db/migrations/1.py"}),
             Change("a/l.py").uses({"db/migrations/1.py"}), Change("db/migrations/1.py")}) ==
      Shown{"db/migrations/1.py", "a/l.py", "z/r.py"});
  CHECK(shown({Change("db/migrations/2.py")
                   .from("db/migrations/old.py")
                   .old_mode("")
                   .new_mode("")
                   .uses({"db/migrations/3.py"}),
               Change("db/migrations/3.py")}) == Shown{"db/migrations/2.py", "db/migrations/3.py"});
  CHECK(shown({Change("cfg/x.json")
                   .from("cfg/old.json")
                   .old_mode("")
                   .new_mode("")
                   .code(false)
                   .uses({"a.ts"}),
               Change("a.ts")}) == Shown{"cfg/x.json", "a.ts"});
}

TEST_CASE("files deleted together after one old import matched them go after its file") {
  ChangedFile user = Change("m.py");
  user.old_imports.push_back({Candidate{.match = Match::suffix, .text = "u.py"}});
  CHECK(shown({user, Change("a/u.py").new_mode(""), Change("b/u.py"), Change("y/u.py"),
               Change("z/u.py").new_mode(""), Change("c1.py").tails({"u.py"}),
               Change("c2.py").tails({"u.py"}), Change("c3.py").tails({"u.py"})}) ==
        Shown{"b/u.py", "y/u.py", "m.py", "c1.py", "c2.py", "c3.py", "a/u.py", "z/u.py"});
}
}
