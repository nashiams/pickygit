#include <doctest/doctest.h>

#include "changes.hpp"

namespace pickygit {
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
