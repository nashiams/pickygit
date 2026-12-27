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
  const std::vector<ChangedFile> files{deleted("a/util.hpp").hunk(1, 0),
                                       Change("b/main.cpp").used({"a/util.hpp"}).hunk(1, 2)};
  CHECK(plan(files) == placed({1, 0}));
  CHECK(shown({Change("b/main.cpp").used({"a/util.hpp"}), deleted("a/util.hpp")}) ==
        Shown{"b/main.cpp", "a/util.hpp"});
  CHECK(shown({deleted("z/util.hpp"), Change("b/main.cpp").used({"z/util.hpp"})}) ==
        Shown{"b/main.cpp", "z/util.hpp"});
}

TEST_CASE("a deletion comes after every file whose old version imported it") {
  CHECK(shown({deleted("a/gone.hpp"), Change("z.cpp").used({"a/gone.hpp"}),
               Change("c.cpp").used({"a/gone.hpp"})}) == Shown{"c.cpp", "z.cpp", "a/gone.hpp"});
  CHECK(shown({deleted("b/gone.hpp").used({"a/also.hpp"}), deleted("a/also.hpp"),
               Change("c.cpp")}) == Shown{"b/gone.hpp", "a/also.hpp", "c.cpp"});
  CHECK(shown({deleted("a.cpp").used({"b.cpp"}), deleted("b.cpp").used({"a.cpp"}),
               Change("0.cpp")}) == Shown{"0.cpp", "a.cpp b.cpp"});
}

TEST_CASE("a deletion nobody imported takes its rule 4 place") {
  CHECK(shown({Change("d.cpp"), deleted("c.hpp"), Change("b.cpp")}) ==
        Shown{"b.cpp", "c.hpp", "d.cpp"});
  CHECK(shown({Change("a/keep.hpp"), Change("z.cpp").used({"a/keep.hpp"})}) ==
        Shown{"a/keep.hpp", "z.cpp"});
}

TEST_CASE("an old import is matched against the files as they were before the change") {
  ChangedFile user = Change("b/y.ts");
  user.old_imports = {either("c/x.ts", "b/x.tsx")};
  CHECK(shown({deleted("b/x.tsx"), added("c/x.ts"), user}) == Shown{"b/y.ts", "b/x.tsx", "c/x.ts"});
  user = Change("c/use.cpp");
  user.old_imports = {either("a/keep.hpp", "b/gone.hpp")};
  CHECK(shown({deleted("b/gone.hpp"), Change("a/keep.hpp"), user}) ==
        Shown{"a/keep.hpp", "b/gone.hpp", "c/use.cpp"});
  user.old_imports = {either("a/r.hpp", "b/gone.hpp")};
  CHECK(shown({added("z/r.hpp").from("a/r.hpp").new_mode(""), deleted("b/gone.hpp"), user}) ==
        Shown{"b/gone.hpp", "c/use.cpp", "z/r.hpp"});
}

TEST_CASE("a deleted config or asset file goes after the files whose old versions imported it") {
  CHECK(shown({Change("b.ts").used({"z.json"}), config("z.json").new_mode("")}) ==
        Shown{"b.ts", "z.json"});
  CHECK(shown({Change("a/app.ts").used({"z/data.json"}), config("z/data.json").new_mode(""),
               Change("a/b.ts")}) == Shown{"a/app.ts", "a/b.ts", "z/data.json"});
  CHECK(shown({Change("src/app.ts").used({"img/logo.png"}), asset("img/logo.png").new_mode(""),
               Change("z.ts")}) == Shown{"src/app.ts", "mechanical: img/logo.png", "z.ts"});
  CHECK(shown({asset("img/new.png"), asset("img/old.png").new_mode(""),
               Change("src/app.ts").used({"img/old.png"})}) ==
        Shown{"src/app.ts", "mechanical: img/new.png img/old.png"});
  CHECK(shown({asset("img/new.png"), asset("img/old.png").new_mode(""),
               Change("a/app.ts").used({"img/old.png"}), Change("b.ts")}) ==
        Shown{"a/app.ts", "b.ts", "mechanical: img/new.png img/old.png"});
  CHECK(shown({Change("db/migrations/1.py").used({"conf/old.json"}),
               config("conf/old.json").new_mode(""), Change("a.py")}) ==
        Shown{"a.py", "db/migrations/1.py", "conf/old.json"});
}

TEST_CASE("a deleted config or asset file stays at the front, after its old importers there") {
  CHECK(shown({Change("a.cpp"), config("z.json").new_mode("")}) == Shown{"z.json", "a.cpp"});
  CHECK(shown({asset("assets/old.png").new_mode(""), asset("assets/new.png").old_mode(""),
               Change("app.ts")}) == Shown{"mechanical: assets/new.png assets/old.png", "app.ts"});
  CHECK(shown({config("src/conf.json").from("src/conf.ts").used({"src/data.json"}),
               config("src/data.json").new_mode(""), added("src/a.ts")}) ==
        Shown{"src/conf.json", "src/data.json", "src/a.ts"});
  CHECK(shown({config("a/data.json").new_mode(""),
               config("z/conf.json").from("z/conf.ts").used({"a/data.json"}), Change("b.ts")}) ==
        Shown{"z/conf.json", "a/data.json", "b.ts"});
  CHECK(shown({config("c/old/x.json").old_mode(""), config("c/old").new_mode(""),
               config("z/conf.json").from("z/conf.ts").used({"c/old"}), config("c/keep.json"),
               Change("m1.ts").uses({"c/keep.json"}), Change("m2.ts").uses({"c/keep.json"})}) ==
        Shown{"c/keep.json", "z/conf.json", "c/old c/old/x.json", "m1.ts", "m2.ts"});
}

TEST_CASE("a deleted file goes after an old importer that is itself deleted") {
  CHECK(shown({asset("img/logo.png").new_mode(""), deleted("src/old.py").used({"img/logo.png"}),
               Change("db/migrations/1.py").used({"src/old.py", "z/old.py"}), deleted("z/old.py"),
               Change("a.py")}) ==
        Shown{"a.py", "db/migrations/1.py", "src/old.py", "mechanical: img/logo.png", "z/old.py"});
  CHECK(shown({config("a/x.json").new_mode(""), config("b/y.json").new_mode("").used({"a/x.json"}),
               config("c/z.json").from("c/z.ts").used({"b/y.json"}), Change("m.ts")}) ==
        Shown{"c/z.json", "b/y.json", "a/x.json", "m.ts"});
}

TEST_CASE("a deleted migration stays among the migrations, after its old importers") {
  const ChangedFile late = Change("a.py").used({"db/migrations/1.py"}).uses({"db/migrations/2.py"});
  CHECK(shown({deleted("db/migrations/1.py"), late, Change("db/migrations/2.py")}) ==
        Shown{"db/migrations/2.py", "a.py", "db/migrations/1.py"});
  CHECK(shown({deleted("db/migrations/1.py"),
               Change("db/migrations/2.py").used({"db/migrations/1.py"}),
               Change("db/migrations/3.py"), Change("a.py")}) ==
        Shown{"a.py", "db/migrations/2.py", "db/migrations/1.py", "db/migrations/3.py"});
  CHECK(shown({deleted("a/helper.py"), Change("db/migrations/1.py").used({"a/helper.py"}),
               Change("db/migrations/2.py"), Change("z.py")}) ==
        Shown{"z.py", "db/migrations/1.py", "db/migrations/2.py", "a/helper.py"});
  CHECK(shown({config("db/migrations").old_mode(""), config("db/migrations/1.sql").new_mode(""),
               Change("x.ts").used({"db/migrations/1.sql"}).uses({"z/migrations/2.sql"}),
               config("z/migrations/2.sql")}) ==
        Shown{"z/migrations/2.sql", "x.ts", "db/migrations db/migrations/1.sql"});
}

TEST_CASE("a deleted file's commit takes the latest of its own and its old importers' places") {
  CHECK(shown({deleted("db/migrations/1.py"), Change("x.py").used({"db/migrations/1.py"}),
               Change("db/migrations/0.py"), Change("db/migrations/2.py"), Change("y.py")}) ==
        Shown{"x.py", "y.py", "db/migrations/0.py", "db/migrations/1.py", "db/migrations/2.py"});
  CHECK(shown({config("z/k.json").new_mode(""), Change("src/c.ts").used({"z/k.json"}),
               config("cfg/x.json").from("cfg/x.ts").used({"z/k.json"}), Change("src/d.ts")}) ==
        Shown{"cfg/x.json", "src/c.ts", "src/d.ts", "z/k.json"});
  CHECK(shown({config("a/u").new_mode(""), Change("a/u/x.ts").from("c/x.ts").used({"z/data.json"}),
               config("z/data.json").new_mode(""), Change("b/m.ts")}) ==
        Shown{"a/u a/u/x.ts", "b/m.ts", "z/data.json"});
  CHECK(shown({asset("z/a.png").new_mode(""), asset("z/b.png").new_mode(""),
               Change("src/app.ts").used({"z/a.png"}), Change("x.ts")}) ==
        Shown{"src/app.ts", "x.ts", "mechanical: z/a.png z/b.png"});
}

TEST_CASE("after the migrations, rule 3 and paths order the other commits, not their own places") {
  CHECK(shown({deleted("c.ts"), Change("db/migrations/1.py").used({"c.ts"}),
               Change("db/migrations/2.py"), Change("z.ts").uses({"db/migrations/2.py"})}) ==
        Shown{"db/migrations/1.py", "db/migrations/2.py", "c.ts", "z.ts"});
  CHECK(shown({config("lib").new_mode(""), added("lib/x.ts"),
               Change("db/migrations/1.py").used({"lib", "z.json"}), config("z.json").new_mode(""),
               Change("a.ts").uses({"lib/x.ts"})}) ==
        Shown{"db/migrations/1.py", "lib lib/x.ts", "a.ts", "z.json"});
}

TEST_CASE("a commit that a deletion moves still waits for what its code imports") {
  CHECK(shown({config("lib").new_mode(""), added("lib/x.ts").uses({"a/l.ts"}),
               Change("a/l.ts").uses({"db/migrations/2.py"}),
               Change("db/migrations/1.py").used({"lib"}), Change("db/migrations/2.py")}) ==
        Shown{"db/migrations/1.py", "db/migrations/2.py", "a/l.ts", "lib lib/x.ts"});
  CHECK(shown({config("lib").new_mode(""), added("lib/x.ts").uses({"m/y.ts"}),
               config("m").new_mode(""), added("m/y.ts"),
               Change("db/migrations/1.py").used({"lib", "m"})}) ==
        Shown{"db/migrations/1.py", "m m/y.ts", "lib lib/x.ts"});
  CHECK(shown({asset("img/old.png").new_mode(""), config("img/conf.json"),
               Change("src/h.ts").uses({"img/conf.json", "src/late.ts"}).used({"img/old.png"}),
               Change("src/late.ts").uses({"db/migrations/2.py"}),
               Change("db/migrations/1.py").used({"img/old.png"}), Change("db/migrations/2.py")}) ==
        Shown{"db/migrations/1.py", "db/migrations/2.py", "src/late.ts",
              "img/conf.json img/old.png src/h.ts"});
}

TEST_CASE("a commit whose only migrations are deleted waits for what its code imports") {
  CHECK(shown({deleted("db/migrations/1.py").used({"p"}), config("p").new_mode(""),
               added("p/x.ts").uses({"db/migrations/3.py"}),
               Change("b.ts").uses({"p/x.ts"}).used({"db/migrations/1.py"}),
               Change("db/migrations/3.py")}) ==
        Shown{"db/migrations/3.py", "b.ts db/migrations/1.py p p/x.ts"});
  CHECK(shown({Change("a.ts"), config("cfg/x.json").uses({"a.ts"}),
               deleted("db/migrations/1.py").used({"p"}), config("p").new_mode(""),
               added("p/x.ts").uses({"db/migrations/3.py"}),
               Change("b.ts").uses({"p/x.ts"}).used({"db/migrations/1.py"}),
               Change("db/migrations/3.py")}) ==
        Shown{"cfg/x.json", "a.ts", "db/migrations/3.py", "b.ts db/migrations/1.py p p/x.ts"});
}

TEST_CASE("a migration keeps its base-name order when a deletion moves what it imports after it") {
  CHECK(shown({asset("fixtures/logo.png"), config("fixtures/seed.json"),
               config("fixtures/old_seed.json").new_mode(""),
               Change("migrations/1.ts").uses({"fixtures/seed.json"}),
               Change("migrations/2.ts").used({"fixtures/old_seed.json"}), Change("a.ts")}) ==
        Shown{"a.ts", "migrations/1.ts", "migrations/2.ts",
              "mechanical: fixtures/logo.png fixtures/old_seed.json fixtures/seed.json"});
}

TEST_CASE(
    "a commit with a migration that still runs keeps base-name order when it deletes a file") {
  CHECK(
      shown(
          {asset("fixtures/logo.png"), config("fixtures/seed.json"),
           config("fixtures/old_seed.json").new_mode(""),
           Change("migrations/1.ts").uses({"fixtures/seed.json"}).used({"fixtures/old_seed.json"}),
           Change("migrations/2.ts").used({"fixtures/old_seed.json"})}) ==
      Shown{"fixtures/logo.png fixtures/old_seed.json fixtures/seed.json migrations/1.ts",
            "migrations/2.ts"});
  CHECK(shown({asset("fixtures/logo.png"), config("fixtures/seed.json"),
               config("fixtures/old_seed.json").new_mode(""),
               added("migrations/1.ts")
                   .from("migrations/0.ts")
                   .new_mode("")
                   .uses({"fixtures/seed.json"})
                   .used({"fixtures/old_seed.json"}),
               Change("migrations/2.ts").used({"fixtures/old_seed.json"})}) ==
        Shown{"fixtures/logo.png fixtures/old_seed.json fixtures/seed.json migrations/1.ts",
              "migrations/2.ts"});
}

TEST_CASE("a pure rename is an edit, never a deletion") {
  CHECK(shown({added("z/r.py").from("a/r.py").new_mode("").uses({"db/migrations/1.py"}),
               Change("a/l.py").uses({"db/migrations/1.py"}), Change("db/migrations/1.py")}) ==
        Shown{"db/migrations/1.py", "a/l.py", "z/r.py"});
  CHECK(shown({added("db/migrations/2.py")
                   .from("db/migrations/old.py")
                   .new_mode("")
                   .uses({"db/migrations/3.py"}),
               Change("db/migrations/3.py")}) == Shown{"db/migrations/2.py", "db/migrations/3.py"});
  CHECK(shown({config("cfg/x.json").from("cfg/old.json").old_mode("").new_mode("").uses({"a.ts"}),
               Change("a.ts")}) == Shown{"cfg/x.json", "a.ts"});
}

TEST_CASE("files deleted together after one old import matched them go after its file") {
  ChangedFile user = Change("m.py");
  user.old_imports.push_back({Candidate{.match = Match::suffix, .text = "u.py"}});
  CHECK(shown({user, deleted("a/u.py"), Change("b/u.py"), Change("y/u.py"), deleted("z/u.py"),
               Change("c1.py").tails({"u.py"}), Change("c2.py").tails({"u.py"}),
               Change("c3.py").tails({"u.py"})}) ==
        Shown{"b/u.py", "y/u.py", "m.py", "c1.py", "c2.py", "c3.py", "a/u.py", "z/u.py"});
}
}
