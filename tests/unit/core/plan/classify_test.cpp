#include <doctest/doctest.h>

#include "changes.hpp"

namespace pickygit {
TEST_CASE("a binary under a migrations segment is a migration, because the path rule wins") {
  CHECK(shown({asset("db/migrations/seed.bin"), Change("src/app.cpp"), asset("db/seed.bin")}) ==
        Shown{"mechanical: db/seed.bin", "src/app.cpp", "db/migrations/seed.bin"});
  CHECK(shown({config("migrations/1.sql"), Change("a.cpp")}) == Shown{"a.cpp", "migrations/1.sql"});
  CHECK(shown({asset("db/migrations.bin"), Change("a.cpp")}) ==
        Shown{"mechanical: db/migrations.bin", "a.cpp"});
  CHECK(shown({config("old_migrations/1.sql"), config("db/migrations"), Change("a.cpp")}) ==
        Shown{"db/migrations", "old_migrations/1.sql", "a.cpp"});
}

TEST_CASE("a binary is an asset even when a grammar parses it") {
  CHECK(shown({Change("a.ts"), Change("src/blob.ts").binary(true)}) ==
        Shown{"mechanical: src/blob.ts", "a.ts"});
}

TEST_CASE("an asset folder holding a readme makes one mechanical commit") {
  CHECK(shown({asset("fonts/b.ttf"), config("fonts/readme.txt"), Change("a.cpp"),
               asset("fonts/bold/c.ttf"), Change("fonts/load.cpp"), asset("fonts/a.ttf")}) ==
        Shown{"mechanical: fonts/a.ttf fonts/b.ttf fonts/readme.txt",
              "mechanical: fonts/bold/c.ttf", "a.cpp", "fonts/load.cpp"});
  CHECK(shown({asset("art/x.png"), config("art/about.txt")}) ==
        Shown{"mechanical: art/about.txt art/x.png"});
  CHECK(shown({asset("logo.png"), config("notes.txt"), asset("icon.png")}) ==
        Shown{"mechanical: icon.png logo.png notes.txt"});
}

TEST_CASE("a test in an import cycle with a chained asset folder joins its commit last") {
  CHECK(shown({config("m"), asset("g/a.png").from("tests/k/a.png"),
               Change("tests/k").uses({"a_test.go"}), config("g/readme.txt").from("m/readme.txt"),
               Change("a_test.go").uses({"tests/k"}), Change("b.go"), Change("h.go"),
               Change("n.go"), Change("z.go")}) ==
        Shown{"b.go", "h.go", "n.go", "z.go", "a_test.go g/a.png g/readme.txt m tests/k"});
}

TEST_CASE("a config file outside asset folders is its own commit, before code") {
  CHECK(shown({Change("a.cpp"), config("docs/b.txt"), asset("img/x.png"), config("docs/a.txt")}) ==
        Shown{"docs/a.txt", "docs/b.txt", "mechanical: img/x.png", "a.cpp"});
}

TEST_CASE("symlinks and submodules are config even when a grammar takes their names") {
  CHECK(
      shown({Change("a/main.cpp"), Change("z/run.py").old_mode("100755").new_mode("100755"),
             deleted("b/old.cpp").old_mode("120000").link(true),
             Change("vendor/lib").old_mode("160000").new_mode("160000").link(true),
             Change("a/link.cpp").old_mode("120000").new_mode("120000").link(true),
             Change("a.cpp").new_mode("120000").link(true), Change("l.cpp").old_mode("120000")}) ==
      Shown{"a.cpp", "a/link.cpp", "b/old.cpp", "vendor/lib", "a/main.cpp", "l.cpp", "z/run.py"});
}

TEST_CASE("binary and symlink come from the caller when the diff shows neither") {
  const ChangedFile chmod = asset("img/a.png").new_mode("100755");
  const ChangedFile moved_a = asset("new/a.png").from("old/a.png").old_mode("").new_mode("");
  const ChangedFile moved_b = asset("new/b.png").from("old/b.png").old_mode("").new_mode("");
  const ChangedFile moved_link = added("c.cpp").from("a.cpp").new_mode("").link(true);
  CHECK(shown({moved_b, Change("m.cpp"), chmod, moved_link, moved_a}) ==
        Shown{"c.cpp", "mechanical: img/a.png", "mechanical: new/a.png new/b.png", "m.cpp"});
}

TEST_CASE("a file that becomes a folder is placed by every file in its commit") {
  CHECK(shown({config("db/schema/migrations/1.sql"), config("db/schema").new_mode(""),
               config("db/migrations/0.sql"), Change("main.cpp"), asset("img/x.png"),
               asset("img/logo").new_mode(""), asset("img/logo/b.png"), asset("img/logo/a.png"),
               config("docs/guide").new_mode(""), asset("docs/guide/a.png"),
               config("src/util").new_mode(""), Change("src/util/a.cpp")}) ==
        Shown{"docs/guide docs/guide/a.png",
              "mechanical: img/logo img/logo/a.png img/logo/b.png img/x.png", "main.cpp",
              "src/util src/util/a.cpp", "db/migrations/0.sql",
              "db/schema db/schema/migrations/1.sql"});
}

TEST_CASE("a commit with migrations goes by its migrations alone, and its other files follow") {
  CHECK(shown({config("migrations/V2__b.sql"), config("A").new_mode(""),
               config("A/migrations/V3__c.sql")}) ==
        Shown{"migrations/V2__b.sql", "A A/migrations/V3__c.sql"});
  CHECK(shown({config("db").new_mode(""), config("db/migrations/9.sql"),
               config("db/migrations/z/1.sql"), config("db/migrations/8.sql"),
               config("migrations/5.sql")}) ==
        Shown{"db db/migrations/8.sql db/migrations/9.sql db/migrations/z/1.sql",
              "migrations/5.sql"});
}

TEST_CASE("migrations come last by base name, and the same base name goes by full path") {
  CHECK(shown({config("db/migrations/2_a.sql"), Change("src/app.cpp"), config("migrations/3.sql"),
               config("db/migrations/z/1_z.sql"), Change("lib/zz.cpp"),
               config("api/migrations/2_a.sql")}) ==
        Shown{"lib/zz.cpp", "src/app.cpp", "db/migrations/z/1_z.sql", "api/migrations/2_a.sql",
              "db/migrations/2_a.sql", "migrations/3.sql"});
}
}
