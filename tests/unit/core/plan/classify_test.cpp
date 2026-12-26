#include <doctest/doctest.h>

#include "changes.hpp"

namespace pickygit {
TEST_CASE("a binary under a migrations segment is a migration, because the path rule wins") {
  CHECK(shown({Change("db/migrations/seed.bin").code(false).binary(true), Change("src/app.cpp"),
               Change("db/seed.bin").code(false).binary(true)}) ==
        Shown{"mechanical: db/seed.bin", "src/app.cpp", "db/migrations/seed.bin"});
  CHECK(shown({Change("migrations/1.sql").code(false), Change("a.cpp")}) ==
        Shown{"a.cpp", "migrations/1.sql"});
  CHECK(shown({Change("db/migrations.bin").code(false).binary(true), Change("a.cpp")}) ==
        Shown{"mechanical: db/migrations.bin", "a.cpp"});
  CHECK(shown({Change("old_migrations/1.sql").code(false), Change("db/migrations").code(false),
               Change("a.cpp")}) == Shown{"db/migrations", "old_migrations/1.sql", "a.cpp"});
}

TEST_CASE("a binary is an asset even when a grammar parses it") {
  CHECK(shown({Change("a.ts"), Change("src/blob.ts").binary(true)}) ==
        Shown{"mechanical: src/blob.ts", "a.ts"});
}

TEST_CASE("an asset folder holding a readme makes one mechanical commit") {
  CHECK(
      shown({Change("fonts/b.ttf").code(false).binary(true), Change("fonts/readme.txt").code(false),
             Change("a.cpp"), Change("fonts/bold/c.ttf").code(false).binary(true),
             Change("fonts/load.cpp"), Change("fonts/a.ttf").code(false).binary(true)}) ==
      Shown{"mechanical: fonts/a.ttf fonts/b.ttf fonts/readme.txt", "mechanical: fonts/bold/c.ttf",
            "a.cpp", "fonts/load.cpp"});
  CHECK(
      shown({Change("art/x.png").code(false).binary(true), Change("art/about.txt").code(false)}) ==
      Shown{"mechanical: art/about.txt art/x.png"});
  CHECK(shown({Change("logo.png").code(false).binary(true), Change("notes.txt").code(false),
               Change("icon.png").code(false).binary(true)}) ==
        Shown{"mechanical: icon.png logo.png notes.txt"});
}

TEST_CASE("a test in an import cycle with a chained asset folder joins its commit last") {
  CHECK(shown({Change("m").code(false),
               Change("g/a.png").from("tests/k/a.png").code(false).binary(true),
               Change("tests/k").uses({"a_test.go"}),
               Change("g/readme.txt").from("m/readme.txt").code(false),
               Change("a_test.go").uses({"tests/k"}), Change("b.go"), Change("h.go"),
               Change("n.go"), Change("z.go")}) ==
        Shown{"b.go", "h.go", "n.go", "z.go", "a_test.go g/a.png g/readme.txt m tests/k"});
}

TEST_CASE("a config file outside asset folders is its own commit, before code") {
  CHECK(shown({Change("a.cpp"), Change("docs/b.txt").code(false),
               Change("img/x.png").code(false).binary(true), Change("docs/a.txt").code(false)}) ==
        Shown{"docs/a.txt", "docs/b.txt", "mechanical: img/x.png", "a.cpp"});
}

TEST_CASE("symlinks and submodules are config even when a grammar takes their names") {
  CHECK(
      shown({Change("a/main.cpp"), Change("z/run.py").old_mode("100755").new_mode("100755"),
             Change("b/old.cpp").old_mode("120000").new_mode("").link(true),
             Change("vendor/lib").old_mode("160000").new_mode("160000").link(true),
             Change("a/link.cpp").old_mode("120000").new_mode("120000").link(true),
             Change("a.cpp").new_mode("120000").link(true), Change("l.cpp").old_mode("120000")}) ==
      Shown{"a.cpp", "a/link.cpp", "b/old.cpp", "vendor/lib", "a/main.cpp", "l.cpp", "z/run.py"});
}

TEST_CASE("binary and symlink come from the caller when the diff shows neither") {
  const ChangedFile chmod = Change("img/a.png").code(false).binary(true).new_mode("100755");
  const ChangedFile moved_a =
      Change("new/a.png").from("old/a.png").old_mode("").new_mode("").code(false).binary(true);
  const ChangedFile moved_b =
      Change("new/b.png").from("old/b.png").old_mode("").new_mode("").code(false).binary(true);
  const ChangedFile moved_link = Change("c.cpp").from("a.cpp").old_mode("").new_mode("").link(true);
  CHECK(shown({moved_b, Change("m.cpp"), chmod, moved_link, moved_a}) ==
        Shown{"c.cpp", "mechanical: img/a.png", "mechanical: new/a.png new/b.png", "m.cpp"});
}

TEST_CASE("a file that becomes a folder is placed by every file in its commit") {
  CHECK(shown({Change("db/schema/migrations/1.sql").code(false),
               Change("db/schema").code(false).new_mode(""),
               Change("db/migrations/0.sql").code(false), Change("main.cpp"),
               Change("img/x.png").code(false).binary(true),
               Change("img/logo").code(false).binary(true).new_mode(""),
               Change("img/logo/b.png").code(false).binary(true),
               Change("img/logo/a.png").code(false).binary(true),
               Change("docs/guide").code(false).new_mode(""),
               Change("docs/guide/a.png").code(false).binary(true),
               Change("src/util").code(false).new_mode(""), Change("src/util/a.cpp")}) ==
        Shown{"docs/guide docs/guide/a.png",
              "mechanical: img/logo img/logo/a.png img/logo/b.png img/x.png", "main.cpp",
              "src/util src/util/a.cpp", "db/migrations/0.sql",
              "db/schema db/schema/migrations/1.sql"});
}

TEST_CASE("a commit with migrations goes by its migrations alone, and its other files follow") {
  CHECK(shown({Change("migrations/V2__b.sql").code(false), Change("A").code(false).new_mode(""),
               Change("A/migrations/V3__c.sql").code(false)}) ==
        Shown{"migrations/V2__b.sql", "A A/migrations/V3__c.sql"});
  CHECK(
      shown({Change("db").code(false).new_mode(""), Change("db/migrations/9.sql").code(false),
             Change("db/migrations/z/1.sql").code(false), Change("db/migrations/8.sql").code(false),
             Change("migrations/5.sql").code(false)}) ==
      Shown{"db db/migrations/8.sql db/migrations/9.sql db/migrations/z/1.sql",
            "migrations/5.sql"});
}

TEST_CASE("migrations come last by base name, and the same base name goes by full path") {
  CHECK(
      shown({Change("db/migrations/2_a.sql").code(false), Change("src/app.cpp"),
             Change("migrations/3.sql").code(false), Change("db/migrations/z/1_z.sql").code(false),
             Change("lib/zz.cpp"), Change("api/migrations/2_a.sql").code(false)}) ==
      Shown{"lib/zz.cpp", "src/app.cpp", "db/migrations/z/1_z.sql", "api/migrations/2_a.sql",
            "db/migrations/2_a.sql", "migrations/3.sql"});
}
}
