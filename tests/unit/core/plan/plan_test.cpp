#include <doctest/doctest.h>

#include <cstdint>
#include <vector>

#include "changes.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
TEST_CASE("no changed file gives no commit") { CHECK(plan(std::vector<Change>{}) == Plan{}); }

TEST_CASE("each changed file is one commit, in byte order of its path within a folder") {
  const std::vector<ChangedFile> files{
      Change("a/z.cpp").hunk(10, 10), Change("\xC3\xA9.cpp").hunk(10, 10),
      Change("a.cpp").hunk(10, 10),   Change("B.cpp").hunk(10, 10),
      Change("a-b.cpp").hunk(10, 10), Change("z.cpp").hunk(10, 10)};
  CHECK(plan(files) == placed({5, 4, 2, 0, 1, 3}));
}

TEST_CASE("every hunk sits in exactly one commit, with the other hunks of its file") {
  const std::vector<ChangedFile> files{Change("m.cpp").hunk(10, 10).hunk(20, 20).hunk(30, 30),
                                       Change("a.cpp"), Change("b.cpp").hunk(10, 10).hunk(20, 20),
                                       Change("c.cpp").hunk(10, 10)};
  CHECK(plan(files) == placed({3, 3, 3, 0, 1, 1, 2}));
}

TEST_CASE("a rename is an edit of the new path") {
  const std::vector<ChangedFile> files{Change("m.cpp").hunk(10, 10),
                                       Change("a_new.cpp").from("z_old.cpp").hunk(10, 10)};
  CHECK(plan(files) == placed({1, 0}));
}

TEST_CASE("a mode-only change is an edit with a commit of its own") {
  const std::vector<ChangedFile> files{Change("z.cpp").hunk(10, 10),
                                       Change("run.sh").new_mode("100755"),
                                       Change("a.cpp").hunk(10, 10)};
  CHECK(plan(files) == placed({2, 1, 0}));
}

TEST_CASE("a file that becomes a folder, or a folder that becomes a file, is one commit") {
  CHECK(shown({added("a/y/z"), Change("ab"), deleted("a"), Change("a.txt"), deleted("q/old"),
               Change("a-b"), added("q"), added("a/x"), Change("b"), Change("a0")}) ==
        Shown{"a a/x a/y/z", "a-b", "a.txt", "a0", "ab", "b", "q q/old"});
}

TEST_CASE("a renamed file joins the files under its old or its new path") {
  CHECK(shown({added("r/x"), added("t").from("u").new_mode(""), Change("m"),
               added("s").from("r").new_mode(""), deleted("t/old")}) ==
        Shown{"m", "t t/old", "r/x s"});
}

TEST_CASE("the same input gives the same plan") {
  const std::vector<ChangedFile> files{Change("src/b.cpp").hunk(10, 10).hunk(20, 20),
                                       Change("src/a.cpp").hunk(10, 10),
                                       Change("lib/c.cpp").hunk(10, 10)};
  const std::vector<ChangedFile> shuffled{files[2], files[0], files[1]};
  CHECK(plan(files) == placed({2, 2, 1, 0}));
  CHECK(plan(shuffled) == placed({0, 2, 2, 1}));
  CHECK(shown(files) == Shown{"lib/c.cpp", "src/a.cpp", "src/b.cpp"});
  CHECK(shown(shuffled) == Shown{"lib/c.cpp", "src/a.cpp", "src/b.cpp"});
}

TEST_CASE("the list of indexes counts from 0, and nothing has no index") {
  CHECK(plan_detail::index_list(3) == std::vector<std::uint32_t>{0, 1, 2});
  CHECK(plan_detail::index_list(0).empty());
}
}
