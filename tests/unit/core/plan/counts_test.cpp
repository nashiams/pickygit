#include <doctest/doctest.h>

#include <vector>

#include "changes.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
Counts counted(const std::vector<ChangedFile>& files) { return count(files, plan(files)); }

const ChangedFile edit =
    Change("src/a.cpp")
        .hunk(1, 1, {" same", "-old", "+new", "+more", "\\ No newline at end of file"})
        .hunk(2, 4, {"--x", "++y", " +z"});
const ChangedFile created = Change("src/new.cpp").old_mode("").hunk(0, 1, {"+a", "+b", "+c"});
const ChangedFile gone = Change("src/gone.cpp").new_mode("").hunk(1, 0, {"-a", "-b"});
const ChangedFile renamed =
    Change("lib/moved.cpp").from("src/old.cpp").old_mode("").new_mode("").hunk(1, 1, {"-a", "+b"});
const ChangedFile new_image =
    Change("img/new.png").old_mode("").code(false).binary(true).bytes(1000);
const ChangedFile changed_image = Change("img/logo.png").code(false).binary(true).bytes(2048);
const ChangedFile gone_image =
    Change("img/old.png").new_mode("").code(false).binary(true).bytes(4096);
}

TEST_CASE("an edit counts its added and removed lines, and nothing else") {
  CHECK(counted({edit}) == Counts{.total = {.files = 1, .lines = 5},
                                  .binary_files = 0,
                                  .binary_bytes = 0,
                                  .commits = {{.files = 1, .lines = 5}}});
}

TEST_CASE("a new file counts its added lines and a deletion its removed lines") {
  CHECK(counted({created}) == Counts{.total = {.files = 1, .lines = 3},
                                     .binary_files = 0,
                                     .binary_bytes = 0,
                                     .commits = {{.files = 1, .lines = 3}}});
  CHECK(counted({gone}) == Counts{.total = {.files = 1, .lines = 2},
                                  .binary_files = 0,
                                  .binary_bytes = 0,
                                  .commits = {{.files = 1, .lines = 2}}});
}

TEST_CASE("a rename counts once") {
  CHECK(counted({renamed}) == Counts{.total = {.files = 1, .lines = 2},
                                     .binary_files = 0,
                                     .binary_bytes = 0,
                                     .commits = {{.files = 1, .lines = 2}}});
}

TEST_CASE("a binary counts no lines and its new size, and a deleted binary no bytes") {
  CHECK(counted({new_image}) == Counts{.total = {.files = 1, .lines = 0},
                                       .binary_files = 1,
                                       .binary_bytes = 1000,
                                       .commits = {{.files = 1, .lines = 0}}});
  ChangedFile marked = changed_image;
  marked.diff.hunks = edit.diff.hunks;
  CHECK(counted({marked}) == Counts{.total = {.files = 1, .lines = 0},
                                    .binary_files = 1,
                                    .binary_bytes = 2048,
                                    .commits = {{.files = 1, .lines = 0}}});
  CHECK(counted({gone_image}) == Counts{.total = {.files = 1, .lines = 0},
                                        .binary_files = 1,
                                        .binary_bytes = 0,
                                        .commits = {{.files = 1, .lines = 0}}});
}

TEST_CASE("binary decides lines and binary counts, whether a grammar parses the file or not") {
  CHECK(counted({Change("a.json").code(false).hunk(1, 1, {"-a", "+b"})}) ==
        Counts{.total = {.files = 1, .lines = 2},
               .binary_files = 0,
               .binary_bytes = 0,
               .commits = {{.files = 1, .lines = 2}}});
  CHECK(counted({Change("src/blob.ts").binary(true).bytes(10).hunk(1, 1, {"-a", "+b"})}) ==
        Counts{.total = {.files = 1, .lines = 0},
               .binary_files = 1,
               .binary_bytes = 10,
               .commits = {{.files = 1, .lines = 0}}});
}

TEST_CASE("a commit counts the lines of every file in it, its tests included") {
  CHECK(counted({Change("src/x_test.cpp").uses({"src/x.cpp"}).hunk(1, 1, {"+one", "+two", "-c"}),
                 Change("src/x.cpp").hunk(1, 1, {"-one", "+two"})}) ==
        Counts{.total = {.files = 2, .lines = 5},
               .binary_files = 0,
               .binary_bytes = 0,
               .commits = {{.files = 2, .lines = 5}}});
}

TEST_CASE("each commit counts its own files and lines, and the totals add them up") {
  const std::vector<ChangedFile> files{edit,      renamed,       gone,      created,
                                       new_image, changed_image, gone_image};
  CHECK(counted(files) == Counts{.total = {.files = 7, .lines = 12},
                                 .binary_files = 3,
                                 .binary_bytes = 3048,
                                 .commits = {{.files = 3, .lines = 0},
                                             {.files = 1, .lines = 3},
                                             {.files = 1, .lines = 5},
                                             {.files = 1, .lines = 2},
                                             {.files = 1, .lines = 2}}});
}
}
