#include <doctest/doctest.h>

#include "changes.hpp"

namespace pickygit {
TEST_CASE("a binary under a migrations segment is a migration, because the path rule wins") {
  CHECK(shown({asset("db/migrations/seed.bin"), Change("src/app.cpp"), asset("db/seed.bin")}) ==
        Shown{"mechanical: db/seed.bin", "src/app.cpp", "db/migrations/seed.bin"});
  CHECK(shown({config("migrations/1.sql"), Change("a.cpp")}) == Shown{"a.cpp", "migrations/1.sql"});
  CHECK(shown({asset("db/migrations.bin"), Change("a.cpp")}) ==
        Shown{"a.cpp", "mechanical: db/migrations.bin"});
  CHECK(shown({config("old_migrations/1.sql"), config("db/migrations"), Change("z.cpp")}) ==
        Shown{"db/migrations", "old_migrations/1.sql", "z.cpp"});
}

TEST_CASE("a binary is an asset even when its ending is a language's") {
  CHECK(shown({Change("a.ts"), Change("src/blob.ts").binary(true)}) ==
        Shown{"a.ts", "mechanical: src/blob.ts"});
}

TEST_CASE(
    "images of one folder make one mechanical commit, and the text beside them stands alone") {
  CHECK(shown({asset("fonts/b.ttf"), config("fonts/readme.txt"), Change("a.cpp"),
               asset("fonts/bold/c.ttf"), Change("fonts/load.cpp"), asset("fonts/a.ttf")}) ==
        Shown{"a.cpp", "mechanical: fonts/a.ttf fonts/b.ttf", "fonts/load.cpp", "fonts/readme.txt",
              "mechanical: fonts/bold/c.ttf"});
}

TEST_CASE("a link goes with the images of its folder, and stands alone where there are none") {
  CHECK(shown({asset("img/a.png"), Change("img/latest").link(true), Change("lib/latest").link(true),
               Change("lib/x.cpp")}) ==
        Shown{"mechanical: img/a.png img/latest", "lib/latest", "lib/x.cpp"});
}

TEST_CASE("binary and symlink come from the caller when the diff shows neither") {
  const Change chmod = asset("img/a.png").new_mode("100755");
  const Change moved_a = asset("new/a.png").from("old/a.png").old_mode("").new_mode("");
  const Change moved_b = asset("new/b.png").from("old/b.png").old_mode("").new_mode("");
  const Change moved_link = added("c.cpp").from("a.cpp").new_mode("").link(true);
  CHECK(shown({moved_b, Change("m.cpp"), chmod, moved_link, moved_a}) ==
        Shown{"c.cpp", "m.cpp", "mechanical: img/a.png", "mechanical: new/a.png new/b.png"});
}

TEST_CASE("a file that becomes a folder is one commit, and a migration in it takes it to the end") {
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

TEST_CASE("files joined through one another are one commit, and wait as one") {
  CHECK(shown({Change("a.cpp"), Change("d.cpp").uses({"a.cpp"}), config("tests").new_mode(""),
               Change("tests/one_test.cpp").uses({"d.cpp"}),
               Change("tests/two_test.cpp").beside("a.cpp"), Change("z.cpp")}) ==
        Shown{"a.cpp d.cpp tests tests/one_test.cpp tests/two_test.cpp", "z.cpp"});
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
  CHECK(shown({added("b/migrations/1.sql"), config("a/migrations/1.sql")}) ==
        Shown{"a/migrations/1.sql", "b/migrations/1.sql"});
}
}
