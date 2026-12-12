#include <doctest/doctest.h>

#include "changes.hpp"
#include "fixture.hpp"
#include "planned.hpp"

namespace pickygit {
TEST_CASE("typescript: an import orders two commits, a cycle is one, a spec joins its file") {
  const Folder repo = fixture("lang/typescript");
  CHECK(shown_in(repo.path()) == Shown{"src/b.spec.ts src/b.ts", "src/a.ts", "src/c.ts src/d.ts"});
}

TEST_CASE("c++: an include orders two commits, a cycle is one, a test joins its header") {
  const Folder repo = fixture("lang/cpp");
  CHECK(shown_in(repo.path()) ==
        Shown{"src/b.hpp tests/b_test.cpp", "src/a.cpp", "src/c.hpp src/d.hpp"});
}

TEST_CASE("rust: a use orders two commits, a cycle is one, a test joins its module") {
  const Folder repo = fixture("lang/rust");
  CHECK(shown_in(repo.path()) ==
        Shown{"src/b.rs tests/it.rs", "src/a.rs", "src/c.rs src/d.rs", "src/lib.rs"});
}

TEST_CASE("python: an import orders two commits, a cycle is one, a test joins its module") {
  const Folder repo = fixture("lang/python");
  CHECK(shown_in(repo.path()) ==
        Shown{"app/models.py tests/test_models.py", "app/main.py", "app/x.py app/y.py"});
}

TEST_CASE("go: an import orders two commits, a cycle is one, a test joins its package") {
  const Folder repo = fixture("lang/go");
  CHECK(shown_in(repo.path()) == Shown{"internal/store/store.go internal/store/store_test.go",
                                       "cmd/app/main.go", "internal/a/a.go internal/b/b.go"});
}
}
