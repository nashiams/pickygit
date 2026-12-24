#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "changes.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
constexpr std::string_view file_to_link = R"(diff --git a/a.cpp b/a.cpp
deleted file mode 100644
index 6d1a0d47b7f73eacb962f3711df06b21ed11f7ca..0000000000000000000000000000000000000000
--- a/a.cpp
+++ /dev/null
@@ -1 +0,0 @@
-int x;
diff --git a/a.cpp b/a.cpp
new file mode 120000
index 0000000000000000000000000000000000000000..94e494bbd0fda386702c7e05312a8cf9fd438391
--- /dev/null
+++ b/a.cpp
@@ -0,0 +1 @@
+b.cpp
\ No newline at end of file
)";
constexpr std::string_view empty_to_link = R"(diff --git a/e.txt b/e.txt
deleted file mode 100644
index e69de29bb2d1d6434b8b29ae775ad8c2e48c5391..0000000000000000000000000000000000000000
diff --git a/e.txt b/e.txt
new file mode 120000
index 0000000000000000000000000000000000000000..3eddab3ca20c14aaf1b71e59b3c4633f167afcc1
--- /dev/null
+++ b/e.txt
@@ -0,0 +1 @@
+t.txt
\ No newline at end of file
)";
constexpr std::string_view link_to_file = R"(diff --git a/l.cpp b/l.cpp
deleted file mode 120000
index 94e494bbd0fda386702c7e05312a8cf9fd438391..0000000000000000000000000000000000000000
--- a/l.cpp
+++ /dev/null
@@ -1 +0,0 @@
-b.cpp
\ No newline at end of file
diff --git a/l.cpp b/l.cpp
new file mode 100644
index 0000000000000000000000000000000000000000..36f783763a1995a26f243b017d6701082405855c
--- /dev/null
+++ b/l.cpp
@@ -0,0 +1 @@
+int l;
)";
constexpr std::string_view link_to_binary = R"(diff --git a/s.png b/s.png
deleted file mode 120000
index 564c936b2b7ac7b593cfa7674675253c649a1eb2..0000000000000000000000000000000000000000
--- a/s.png
+++ /dev/null
@@ -1 +0,0 @@
-x.png
\ No newline at end of file
diff --git a/s.png b/s.png
new file mode 100644
index 0000000000000000000000000000000000000000..f584f4041fdb85307f985f76fce8c128a0d12921
GIT binary patch
literal 6
NcmeAS@N;Ki1ONuw0dN2S

literal 0
HcmV?d00001

)";
constexpr std::string_view binary_to_link = R"(diff --git a/s.png b/s.png
deleted file mode 100644
index f8c66b2cc3f26b7bf6c098d0b08b710338a6a1ae..0000000000000000000000000000000000000000
GIT binary patch
literal 0
HcmV?d00001

literal 8
PcmZQzEXYe|`2P<832g&J

diff --git a/s.png b/s.png
new file mode 120000
index 0000000000000000000000000000000000000000..564c936b2b7ac7b593cfa7674675253c649a1eb2
--- /dev/null
+++ b/s.png
@@ -0,0 +1 @@
+x.png
\ No newline at end of file
)";
constexpr std::string_view file_to_folder = R"(diff --git a/a b/a
deleted file mode 100644
index 5626abf0f72e58d7a153368ba57db4c673c0e171..0000000000000000000000000000000000000000
--- a/a
+++ /dev/null
@@ -1 +0,0 @@
-one
diff --git a/a/x b/a/x
new file mode 100644
index 0000000000000000000000000000000000000000..587be6b4c3f93f93c489c0111bba5596147a26cb
--- /dev/null
+++ b/a/x
@@ -0,0 +1 @@
+x
)";
constexpr std::string_view zeros = "0000000000000000000000000000000000000000";
constexpr std::string_view no_newline = "\\ No newline at end of file";
}

TEST_CASE("a file that becomes a symlink is one file with the old side of the first block") {
  CHECK(parse_diff(file_to_link) ==
        std::vector{FileDiff{.old_path = "a.cpp",
                             .new_path = "a.cpp",
                             .old_mode = "100644",
                             .new_mode = "120000",
                             .old_id = "6d1a0d47b7f73eacb962f3711df06b21ed11f7ca",
                             .new_id = "94e494bbd0fda386702c7e05312a8cf9fd438391",
                             .binary = false,
                             .hunks = {{.old_start = 1,
                                        .old_count = 1,
                                        .new_start = 0,
                                        .new_count = 0,
                                        .lines = {"-int x;"}},
                                       {.old_start = 0,
                                        .old_count = 0,
                                        .new_start = 1,
                                        .new_count = 1,
                                        .lines = {"+b.cpp", std::string(no_newline)}}}}});
}

TEST_CASE("an empty file that becomes a symlink has only the hunk of its new side") {
  CHECK(parse_diff(empty_to_link) ==
        std::vector{FileDiff{.old_path = "e.txt",
                             .new_path = "e.txt",
                             .old_mode = "100644",
                             .new_mode = "120000",
                             .old_id = "e69de29bb2d1d6434b8b29ae775ad8c2e48c5391",
                             .new_id = "3eddab3ca20c14aaf1b71e59b3c4633f167afcc1",
                             .binary = false,
                             .hunks = {{.old_start = 0,
                                        .old_count = 0,
                                        .new_start = 1,
                                        .new_count = 1,
                                        .lines = {"+t.txt", std::string(no_newline)}}}}});
}

TEST_CASE("a symlink that becomes a file is one file with the new side of the second block") {
  CHECK(parse_diff(link_to_file) ==
        std::vector{FileDiff{.old_path = "l.cpp",
                             .new_path = "l.cpp",
                             .old_mode = "120000",
                             .new_mode = "100644",
                             .old_id = "94e494bbd0fda386702c7e05312a8cf9fd438391",
                             .new_id = "36f783763a1995a26f243b017d6701082405855c",
                             .binary = false,
                             .hunks = {{.old_start = 1,
                                        .old_count = 1,
                                        .new_start = 0,
                                        .new_count = 0,
                                        .lines = {"-b.cpp", std::string(no_newline)}},
                                       {.old_start = 0,
                                        .old_count = 0,
                                        .new_start = 1,
                                        .new_count = 1,
                                        .lines = {"+int l;"}}}}});
}

TEST_CASE("a symlink that becomes a binary is one binary file") {
  CHECK(parse_diff(link_to_binary) ==
        std::vector{FileDiff{.old_path = "s.png",
                             .new_path = "s.png",
                             .old_mode = "120000",
                             .new_mode = "100644",
                             .old_id = "564c936b2b7ac7b593cfa7674675253c649a1eb2",
                             .new_id = "f584f4041fdb85307f985f76fce8c128a0d12921",
                             .binary = true,
                             .hunks = {{.old_start = 1,
                                        .old_count = 1,
                                        .new_start = 0,
                                        .new_count = 0,
                                        .lines = {"-x.png", std::string(no_newline)}}}}});
}

TEST_CASE("a binary that becomes a symlink is one binary file with the hunk of its new side") {
  CHECK(parse_diff(binary_to_link) ==
        std::vector{FileDiff{.old_path = "s.png",
                             .new_path = "s.png",
                             .old_mode = "100644",
                             .new_mode = "120000",
                             .old_id = "f8c66b2cc3f26b7bf6c098d0b08b710338a6a1ae",
                             .new_id = "564c936b2b7ac7b593cfa7674675253c649a1eb2",
                             .binary = true,
                             .hunks = {{.old_start = 0,
                                        .old_count = 0,
                                        .new_start = 1,
                                        .new_count = 1,
                                        .lines = {"+x.png", std::string(no_newline)}}}}});
}

TEST_CASE("a deleted file and a new file under its path stay two files") {
  CHECK(parse_diff(file_to_folder) ==
        std::vector{FileDiff{.old_path = "a",
                             .new_path = "a",
                             .old_mode = "100644",
                             .new_mode = "",
                             .old_id = "5626abf0f72e58d7a153368ba57db4c673c0e171",
                             .new_id = std::string(zeros),
                             .hunks = {{.old_start = 1,
                                        .old_count = 1,
                                        .new_start = 0,
                                        .new_count = 0,
                                        .lines = {"-one"}}}},
                    FileDiff{.old_path = "a/x",
                             .new_path = "a/x",
                             .old_mode = "",
                             .new_mode = "100644",
                             .old_id = std::string(zeros),
                             .new_id = "587be6b4c3f93f93c489c0111bba5596147a26cb",
                             .hunks = {{.old_start = 0,
                                        .old_count = 0,
                                        .new_start = 1,
                                        .new_count = 1,
                                        .lines = {"+x"}}}}});
}

TEST_CASE("a type change is one commit, and moves as a whole") {
  const std::vector<FileDiff> files =
      parse_diff(std::string(link_to_file) + std::string(empty_to_link) + std::string(file_to_link))
          .value_or(std::vector<FileDiff>{});
  std::vector<ChangedFile> changes;
  for (const FileDiff& file : files) {
    changes.push_back(ChangedFile{.diff = file, .link = file.new_mode == "120000"});
  }
  std::vector<std::string> ids;
  const std::vector<Slot> slots = slots_of(changes);
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    ids.push_back(id_of(changes, slots, Piece{.slot = slot}));
  }
  CHECK(ids == std::vector<std::string>{"l.cpp:0", "e.txt:0", "a.cpp:0"});
  CHECK(plan(changes) == placed({2, 1, 0}));
}
}
