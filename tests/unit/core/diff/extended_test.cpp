#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"

namespace pickygit {
namespace {
constexpr std::string_view pure_rename = R"(diff --git a/pure_old.txt b/pure_new.txt
similarity index 100%
rename from pure_old.txt
rename to pure_new.txt
)";
constexpr std::string_view rename_with_edit = R"(diff --git a/ren_old.txt b/ren_new.txt
similarity index 87%
rename from ren_old.txt
rename to ren_new.txt
index 71ac1b5791204c80666ab1a4f9886b79e982739c..b9a82af054004ae75bdcf37f94b0215ab84fae9f 100644
--- a/ren_old.txt
+++ b/ren_new.txt
@@ -5,4 +5,4 @@ d
 e
 f
 g
-h
+H
)";
constexpr std::string_view mode_only = R"(diff --git a/mode.sh b/mode.sh
old mode 100644
new mode 100755
)";
constexpr std::string_view symlink = R"(diff --git a/newlink b/newlink
new file mode 120000
index 0000000000000000000000000000000000000000..27fa34919ae70aa0d7eaccdfbf393cfc440e7d25
--- /dev/null
+++ b/newlink
@@ -0,0 +1 @@
+other
\ No newline at end of file
)";
constexpr std::string_view submodule = R"(diff --git a/sub b/sub
index 098c8e15a574d5a2f84e596daeb8ac3913bde079..00ca5215eed540958c2755c1f15df6af49e02c8e 160000
--- a/sub
+++ b/sub
@@ -1 +1 @@
-Subproject commit 098c8e15a574d5a2f84e596daeb8ac3913bde079
+Subproject commit 00ca5215eed540958c2755c1f15df6af49e02c8e
)";
constexpr std::string_view new_binary = R"(diff --git a/new.bin b/new.bin
new file mode 100644
index 0000000000000000000000000000000000000000..f8619d3a35267a7b54f09715e53bb91425ca86c9
GIT binary patch
literal 7
OcmZQzU|`5gEe8Msk^xHq

literal 0
HcmV?d00001

)";
constexpr std::string_view edited_binary = R"(diff --git a/edited.bin b/edited.bin
index d3f809cf21857dc722c688b4311d3554910f8e5e..111ac85e6788a956e55197d364790d2e6949d916 100644
GIT binary patch
delta 9
Qcmcc2f0=*7C3Z$;02JK=QUCw|

delta 9
Qcmcc2f0=*7C3Z$802JH<Q2+n{

)";
constexpr std::string_view deleted_binary = R"(diff --git a/gone.bin b/gone.bin
deleted file mode 100644
index 2c8eac44e7b1d5e7195f112c6f34c1f7bf039a24..0000000000000000000000000000000000000000
GIT binary patch
literal 0
HcmV?d00001

literal 5
McmZQb&(BK*00b`qssI20

)";

std::optional<FileDiff> one_file(std::string_view text) {
  const auto files = parse_diff(text);
  if (!files || files->size() != 1) {
    return std::nullopt;
  }
  return files->front();
}

std::string data(char tag, std::size_t size) {
  return std::string(1, tag) + std::string(size, '0');
}

std::optional<FileDiff> binary_with(const std::vector<std::string>& patch) {
  std::string text = "diff --git a/b.bin b/b.bin\nnew file mode 100644\nGIT binary patch\n";
  for (const std::string& line : patch) {
    text += line + "\n";
  }
  return one_file(text);
}

std::optional<FileDiff> with_header(std::string_view names, std::string_view header) {
  return one_file("diff --git " + std::string(names) + "\n" + std::string(header));
}
}

TEST_CASE("a pure rename has both paths and nothing else") {
  CHECK(one_file(pure_rename) == FileDiff{.old_path = "pure_old.txt",
                                          .new_path = "pure_new.txt",
                                          .old_mode = "",
                                          .new_mode = "",
                                          .old_id = "",
                                          .new_id = "",
                                          .binary = false,
                                          .hunks = {}});
}

TEST_CASE("a rename with edits has both paths, the ids and the hunk") {
  CHECK(one_file(rename_with_edit) ==
        FileDiff{.old_path = "ren_old.txt",
                 .new_path = "ren_new.txt",
                 .old_mode = "100644",
                 .new_mode = "100644",
                 .old_id = "71ac1b5791204c80666ab1a4f9886b79e982739c",
                 .new_id = "b9a82af054004ae75bdcf37f94b0215ab84fae9f",
                 .binary = false,
                 .hunks = {{.old_start = 5,
                            .old_count = 4,
                            .new_start = 5,
                            .new_count = 4,
                            .lines = {" e", " f", " g", "-h", "+H"}}}});
}

TEST_CASE("a mode change has both modes and no hunk") {
  CHECK(one_file(mode_only) == FileDiff{.old_path = "mode.sh",
                                        .new_path = "mode.sh",
                                        .old_mode = "100644",
                                        .new_mode = "100755",
                                        .hunks = {}});
}

TEST_CASE("a symlink and a submodule keep their modes") {
  CHECK(one_file(symlink) ==
        FileDiff{.old_path = "newlink",
                 .new_path = "newlink",
                 .old_mode = "",
                 .new_mode = "120000",
                 .old_id = "0000000000000000000000000000000000000000",
                 .new_id = "27fa34919ae70aa0d7eaccdfbf393cfc440e7d25",
                 .hunks = {{.old_start = 0,
                            .old_count = 0,
                            .new_start = 1,
                            .new_count = 1,
                            .lines = {"+other", "\\ No newline at end of file"}}}});
  CHECK(one_file(submodule) ==
        FileDiff{
            .old_path = "sub",
            .new_path = "sub",
            .old_mode = "160000",
            .new_mode = "160000",
            .old_id = "098c8e15a574d5a2f84e596daeb8ac3913bde079",
            .new_id = "00ca5215eed540958c2755c1f15df6af49e02c8e",
            .hunks = {{.old_start = 1,
                       .old_count = 1,
                       .new_start = 1,
                       .new_count = 1,
                       .lines = {"-Subproject commit 098c8e15a574d5a2f84e596daeb8ac3913bde079",
                                 "+Subproject commit 00ca5215eed540958c2755c1f15df6af49e02c8e"}}}});
}

TEST_CASE("a new, an edited and a deleted binary are marked binary and have no hunk") {
  CHECK(one_file(new_binary) == FileDiff{.old_path = "new.bin",
                                         .new_path = "new.bin",
                                         .old_mode = "",
                                         .new_mode = "100644",
                                         .old_id = "0000000000000000000000000000000000000000",
                                         .new_id = "f8619d3a35267a7b54f09715e53bb91425ca86c9",
                                         .binary = true,
                                         .hunks = {}});
  CHECK(one_file(edited_binary) == FileDiff{.old_path = "edited.bin",
                                            .new_path = "edited.bin",
                                            .old_mode = "100644",
                                            .new_mode = "100644",
                                            .old_id = "d3f809cf21857dc722c688b4311d3554910f8e5e",
                                            .new_id = "111ac85e6788a956e55197d364790d2e6949d916",
                                            .binary = true,
                                            .hunks = {}});
  CHECK(one_file(deleted_binary) == FileDiff{.old_path = "gone.bin",
                                             .new_path = "gone.bin",
                                             .old_mode = "100644",
                                             .new_mode = "",
                                             .old_id = "2c8eac44e7b1d5e7195f112c6f34c1f7bf039a24",
                                             .new_id = "0000000000000000000000000000000000000000",
                                             .binary = true,
                                             .hunks = {}});
}

TEST_CASE("a binary between two text files ends at its second block") {
  const std::string text = std::string(new_binary) + std::string(mode_only);
  CHECK(parse_diff(text) == std::vector{one_file(new_binary).value_or(FileDiff{}),
                                        one_file(mode_only).value_or(FileDiff{})});
}

TEST_CASE("each data line tag stands for its byte count") {
  const std::string full = data('z', 65);
  const std::string tail = data('H', 10);
  const FileDiff readable{
      .old_path = "b.bin", .new_path = "b.bin", .new_mode = "100644", .binary = true, .hunks = {}};
  for (std::size_t bytes = 1; bytes <= 52; ++bytes) {
    const char tag = static_cast<char>(bytes <= 26 ? 'A' + bytes - 1 : 'a' + bytes - 27);
    const std::size_t size = (bytes + 3) / 4 * 5;
    for (std::size_t length = size - 5; length <= size + 5; ++length) {
      CAPTURE(bytes);
      CAPTURE(length);
      const std::string line = data(tag, length);
      const std::optional<FileDiff> expected =
          length == size ? std::optional{readable} : std::nullopt;
      CHECK(binary_with({"literal 1", full, line, "", "literal 0", tail, ""}) == expected);
      CHECK(binary_with({"literal 1", line, full, "", "literal 0", tail, ""}) == expected);
      CHECK(binary_with({"delta 1", full, line, full, "", "literal 0", tail, ""}) == expected);
      CHECK(binary_with({"literal 1", tail, "", "literal 0", full, line, full, ""}) == expected);
      CHECK(binary_with({"literal 1", tail, "", "delta 0", full, line, full, ""}) == expected);
    }
  }
}

TEST_CASE("a broken binary block is unreadable") {
  const std::string tail = data('H', 10);
  CHECK(binary_with({"literal 1", data('A', 4), "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 4", data('D', 10), "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 9", data('z', 70), "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 9", "~", "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 9", data('{', 70), "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 9", data('0', 5), "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal x", tail, "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"copy 8", tail, "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 8", tail, "", "literal 0", tail}) == std::nullopt);
  CHECK(binary_with({"literal 8", tail, "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 8", tail, " ", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({"literal 8", tail, ""}) == std::nullopt);
  CHECK(binary_with({"", "literal 8", tail, "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({tail, "", "literal 0", tail, ""}) == std::nullopt);
  CHECK(binary_with({}) == std::nullopt);
}

TEST_CASE("a similarity index is a number and a percent sign") {
  const std::string rename = "rename from a\nrename to b\n";
  CHECK(with_header("a/a b/b", "similarity index 5%\n" + rename) ==
        FileDiff{.old_path = "a", .new_path = "b", .hunks = {}});
  CHECK(with_header("a/a b/b", "similarity index 100\n" + rename) == std::nullopt);
  CHECK(with_header("a/a b/b", "similarity index x%\n" + rename) == std::nullopt);
}

TEST_CASE("rename paths can be quoted, and a rename needs both paths") {
  const std::string quoted = "rename from \"tab\\tname\"\nrename to \"new\\tname\"\n";
  CHECK(with_header("\"a/tab\\tname\" \"b/new\\tname\"", quoted) ==
        FileDiff{.old_path = "tab\tname", .new_path = "new\tname", .hunks = {}});
  CHECK(with_header("a/a b/bb", "rename from a\n") == std::nullopt);
  CHECK(with_header("a/aa b/b", "rename to b\n") == std::nullopt);
  CHECK(with_header("a/a b/b", "rename from \nrename to b\n") == std::nullopt);
  const std::string edit = "--- a/a\n+++ b/b\n@@ -1 +1 @@\n-x\n+y\n";
  CHECK(with_header("a/a b/b", "rename from \nrename to b\n" + edit) == std::nullopt);
  CHECK(with_header("a/a b/b", "rename from a\nrename to \n" + edit) == std::nullopt);
}

TEST_CASE("modes outside git's four are unreadable") {
  CHECK(with_header("a/m b/m", "old mode 100600\nnew mode 100755\n") == std::nullopt);
  CHECK(with_header("a/m b/m", "old mode 100644\nnew mode 120001\n") == std::nullopt);
  CHECK(with_header("a/m b/m", "old mode 160000\nnew mode 120000\n") ==
        FileDiff{.old_path = "m", .new_path = "m", .old_mode = "160000", .new_mode = "120000"});
}
}
