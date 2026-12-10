#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"

namespace pickygit {
namespace {
constexpr std::string_view edit = R"(diff --git a/edit.txt b/edit.txt
index 4cb29ea38f70d7c61b2a3a25b02e3bdf44905402..ddc897f039f57aa91e16efa6dfde386c4255206f 100644
--- a/edit.txt
+++ b/edit.txt
@@ -1,3 +1,3 @@
 one
-two
+TWO
 three
)";
constexpr std::string_view added = R"(diff --git a/new.txt b/new.txt
new file mode 100755
index 0000000000000000000000000000000000000000..3e757656cf36eca53338e520d134963a44f793f8
--- /dev/null
+++ b/new.txt
@@ -0,0 +1 @@
+new
)";
constexpr std::string_view deleted = R"(diff --git a/del.txt b/del.txt
deleted file mode 100644
index 286c5f5776916d7d7d5849988ca9d83e722cf9c2..0000000000000000000000000000000000000000
--- a/del.txt
+++ /dev/null
@@ -1 +0,0 @@
-gone
)";
constexpr std::string_view empty = R"(diff --git a/empty.txt b/empty.txt
new file mode 100644
index 0000000000000000000000000000000000000000..e69de29bb2d1d6434b8b29ae775ad8c2e48c5391
)";
constexpr std::string_view no_newline = R"(diff --git a/nonl.txt b/nonl.txt
index 1a9d148bf98de813bde551440c93d0af108af1b3..7adf2e50d93981ee83810afbd3ab196550ea123c 100644
--- a/nonl.txt
+++ b/nonl.txt
@@ -1 +1 @@ int main()
-nonl
\ No newline at end of file
+nonl2
\ No newline at end of file
)";
constexpr std::string_view quoted = R"(diff --git "a/tab\tname" "b/tab\tname"
index bca70f35318f31dd1d1d1d2d2e64c19b880899ff..8a08eba85c872cd83776ed37dd9c6de453c789c2 100644
--- "a/tab\tname"
+++ "b/tab\tname"
@@ -1 +1,2 @@
 q
+r
)";
constexpr std::string_view old_id = "1111111111111111111111111111111111111111";
constexpr std::string_view new_id = "2222222222222222222222222222222222222222";

std::string index_line(std::string_view from, std::string_view to, std::string_view mode) {
  return "index " + std::string(from) + ".." + std::string(to) + std::string(mode) + "\n";
}

std::string file_with(std::string_view names, std::string_view rest) {
  return "diff --git " + std::string(names) + "\n" + std::string(rest);
}

std::string text_file(std::string_view labels, std::string_view hunks) {
  return file_with(
      "a/f b/f", index_line(old_id, new_id, " 100644") + std::string(labels) + std::string(hunks));
}

std::optional<FileDiff> one_file(std::string_view text) {
  const auto files = parse_diff(text);
  if (!files || files->size() != 1) {
    return std::nullopt;
  }
  return files->front();
}

std::optional<std::string> path_of(std::string_view names) {
  const auto file = one_file(file_with(names, "new file mode 100644\n"));
  if (!file) {
    return std::nullopt;
  }
  return file->new_path;
}

std::optional<std::string> quoted_path(std::string_view escaped) {
  return path_of("\"a/" + std::string(escaped) + "\" \"b/" + std::string(escaped) + "\"");
}

std::optional<std::vector<Hunk>> hunks_of(std::string_view hunks) {
  const auto file = one_file(text_file("--- a/f\n+++ b/f\n", hunks));
  if (!file) {
    return std::nullopt;
  }
  return file->hunks;
}
}

TEST_CASE("an edit gives its paths, modes, blob ids and hunk") {
  CHECK(one_file(edit) == FileDiff{.old_path = "edit.txt",
                                   .new_path = "edit.txt",
                                   .old_mode = "100644",
                                   .new_mode = "100644",
                                   .old_id = "4cb29ea38f70d7c61b2a3a25b02e3bdf44905402",
                                   .new_id = "ddc897f039f57aa91e16efa6dfde386c4255206f",
                                   .hunks = {{.old_start = 1,
                                              .old_count = 3,
                                              .new_start = 1,
                                              .new_count = 3,
                                              .lines = {" one", "-two", "+TWO", " three"}}}});
}

TEST_CASE("a new file has no old mode, and a deleted file no new mode") {
  CHECK(one_file(added) == FileDiff{.old_path = "new.txt",
                                    .new_path = "new.txt",
                                    .old_mode = "",
                                    .new_mode = "100755",
                                    .old_id = "0000000000000000000000000000000000000000",
                                    .new_id = "3e757656cf36eca53338e520d134963a44f793f8",
                                    .hunks = {{.old_start = 0,
                                               .old_count = 0,
                                               .new_start = 1,
                                               .new_count = 1,
                                               .lines = {"+new"}}}});
  CHECK(one_file(deleted) == FileDiff{.old_path = "del.txt",
                                      .new_path = "del.txt",
                                      .old_mode = "100644",
                                      .new_mode = "",
                                      .old_id = "286c5f5776916d7d7d5849988ca9d83e722cf9c2",
                                      .new_id = "0000000000000000000000000000000000000000",
                                      .hunks = {{.old_start = 1,
                                                 .old_count = 1,
                                                 .new_start = 0,
                                                 .new_count = 0,
                                                 .lines = {"-gone"}}}});
}

TEST_CASE("an empty new file takes its path from the diff --git line and has no hunk") {
  CHECK(one_file(empty) == FileDiff{.old_path = "empty.txt",
                                    .new_path = "empty.txt",
                                    .old_mode = "",
                                    .new_mode = "100644",
                                    .old_id = "0000000000000000000000000000000000000000",
                                    .new_id = "e69de29bb2d1d6434b8b29ae775ad8c2e48c5391",
                                    .hunks = {}});
}

TEST_CASE("a no-newline marker stays in the hunk and counts on neither side") {
  CHECK(one_file(no_newline) ==
        FileDiff{.old_path = "nonl.txt",
                 .new_path = "nonl.txt",
                 .old_mode = "100644",
                 .new_mode = "100644",
                 .old_id = "1a9d148bf98de813bde551440c93d0af108af1b3",
                 .new_id = "7adf2e50d93981ee83810afbd3ab196550ea123c",
                 .hunks = {{.old_start = 1,
                            .old_count = 1,
                            .new_start = 1,
                            .new_count = 1,
                            .lines = {"-nonl", "\\ No newline at end of file", "+nonl2",
                                      "\\ No newline at end of file"}}}});
}

TEST_CASE("a count left out of a hunk header means 1, and each hunk keeps its own counts") {
  CHECK(
      hunks_of("@@ -1,2 +1,3 @@\n-a\n+A\n+B\n b\n@@ -9 +10,0 @@\n-i\n") ==
      std::vector{
          Hunk{.old_start = 1,
               .old_count = 2,
               .new_start = 1,
               .new_count = 3,
               .lines = {"-a", "+A", "+B", " b"}},
          Hunk{.old_start = 9, .old_count = 1, .new_start = 10, .new_count = 0, .lines = {"-i"}}});
  CHECK(hunks_of("@@ -4294967295 +4294967295 @@\n-a\n+b\n") ==
        std::vector{Hunk{.old_start = 4294967295,
                         .old_count = 1,
                         .new_start = 4294967295,
                         .new_count = 1,
                         .lines = {"-a", "+b"}}});
}

TEST_CASE("several files come back in the order of the diff") {
  CHECK(parse_diff(std::string(deleted) + std::string(edit) + std::string(added) +
                   std::string(empty)) ==
        std::vector{one_file(deleted).value_or(FileDiff{}), one_file(edit).value_or(FileDiff{}),
                    one_file(added).value_or(FileDiff{}), one_file(empty).value_or(FileDiff{})});
}

TEST_CASE("no text is an empty diff") { CHECK(parse_diff("") == std::vector<FileDiff>{}); }

TEST_CASE("a path git quotes is unquoted") {
  CHECK(one_file(quoted) == FileDiff{.old_path = "tab\tname",
                                     .new_path = "tab\tname",
                                     .old_mode = "100644",
                                     .new_mode = "100644",
                                     .old_id = "bca70f35318f31dd1d1d1d2d2e64c19b880899ff",
                                     .new_id = "8a08eba85c872cd83776ed37dd9c6de453c789c2",
                                     .hunks = {{.old_start = 1,
                                                .old_count = 1,
                                                .new_start = 1,
                                                .new_count = 2,
                                                .lines = {" q", "+r"}}}});
  const std::string_view quote = R"(quo\"te)";
  const std::string_view backslash = R"(back\\slash)";
  const std::string_view letters = R"(\a\b\t\n\v\f\r)";
  const std::string_view del = R"(del\177x)";
  const std::string_view nul = R"(nul\000)";
  const std::string_view top = R"(top\377)";
  CHECK(quoted_path(quote) == "quo\"te");
  CHECK(quoted_path(backslash) == "back\\slash");
  CHECK(quoted_path(letters) == "\a\b\t\n\v\f\r");
  CHECK(quoted_path(del) == "del\x7Fx");
  CHECK(quoted_path(nul) == std::string("nul\0", 4));
  CHECK(quoted_path(top) == "top\xFF");
}

TEST_CASE("a quoted path that is not well formed is unreadable") {
  const std::string_view past_a_byte = R"(x\400)";
  const std::string_view not_octal = R"(x\018)";
  const std::string_view below_octal = R"(x\1/0)";
  const std::string_view short_octal = R"(x\12)";
  const std::string_view unknown = R"(x\q)";
  const std::string_view trailing = R"(x\)";
  CHECK(quoted_path(past_a_byte) == std::nullopt);
  CHECK(quoted_path(not_octal) == std::nullopt);
  CHECK(quoted_path(below_octal) == std::nullopt);
  CHECK(quoted_path(short_octal) == std::nullopt);
  CHECK(quoted_path(unknown) == std::nullopt);
  CHECK(quoted_path(trailing) == std::nullopt);
  CHECK(path_of("\"a/x \"b/x") == std::nullopt);
}

TEST_CASE("the diff --git line names a file only when both halves name the same path") {
  CHECK(path_of("a/x b/x") == "x");
  CHECK(path_of("a/x y b/x y") == "x y");
  CHECK(path_of("a/xyb/x") == std::nullopt);
  CHECK(path_of("a/x c/x") == std::nullopt);
  CHECK(path_of("c/x b/x") == std::nullopt);
  CHECK(path_of("a/x b/y") == std::nullopt);
  CHECK(path_of("a/ b/") == std::nullopt);
  CHECK(path_of("") == std::nullopt);
}

TEST_CASE("--- and +++ name the paths, with a tab after a name that has a space") {
  const std::string hunk = "@@ -1 +1 @@\n-a\n+b\n";
  CHECK(one_file(file_with("a/x y b/z w", index_line(old_id, new_id, " 100644") +
                                              "--- a/x y\t\n+++ b/z w\t\n" + hunk)) ==
        FileDiff{.old_path = "x y",
                 .new_path = "z w",
                 .old_mode = "100644",
                 .new_mode = "100644",
                 .old_id = std::string(old_id),
                 .new_id = std::string(new_id),
                 .hunks = {{.old_start = 1,
                            .old_count = 1,
                            .new_start = 1,
                            .new_count = 1,
                            .lines = {"-a", "+b"}}}});
  CHECK(one_file(file_with("a/x b/yy", "new file mode 100644\n" + index_line(old_id, new_id, "") +
                                           "--- /dev/null\n+++ b/yy\n@@ -0,0 +1 @@\n+b\n")) ==
        std::nullopt);
}

TEST_CASE("bad --- and +++ lines are unreadable") {
  const std::string hunk = "@@ -1 +1 @@\n-a\n+b\n";
  CHECK(one_file(text_file("--- b/f\n+++ b/f\n", hunk)) == std::nullopt);
  CHECK(one_file(text_file("--- a/f\n+++ a/f\n", hunk)) == std::nullopt);
  CHECK(one_file(text_file("--- a/\n+++ b/f\n", hunk)) == std::nullopt);
  CHECK(one_file(text_file("--- a/f\n", hunk)) == std::nullopt);
  CHECK(one_file(text_file("--- a/f\n", "")) == std::nullopt);
  CHECK(one_file(text_file("--- a/f\n+++ b/f\n", "")) == std::nullopt);
}

TEST_CASE("text that is not a diff, or that does not end in a newline, is unreadable") {
  CHECK(parse_diff("hello\n") == std::nullopt);
  CHECK(parse_diff("\n") == std::nullopt);
  CHECK(parse_diff("x\n" + std::string(edit)) == std::nullopt);
  CHECK(parse_diff(edit.substr(0, edit.size() - 1)) == std::nullopt);
  CHECK(parse_diff(std::string(edit) + "diff --git a/y b/y\n") == std::nullopt);
}

TEST_CASE("a truncated header is unreadable") {
  CHECK(parse_diff("diff --git a/x b/x\n") == std::nullopt);
  CHECK(parse_diff(file_with("a/x b/x", "index 0000\n")) == std::nullopt);
  CHECK(parse_diff(file_with("a/x b/x", "new file mo\n")) == std::nullopt);
}

TEST_CASE("blob ids are 40 or 64 lower-case hex digits, and modes are git's") {
  const std::string from(64, 'a');
  const std::string to(64, 'f');
  CHECK(one_file(file_with("a/x b/x", index_line(from, to, " 100755"))) ==
        FileDiff{.old_path = "x",
                 .new_path = "x",
                 .old_mode = "100755",
                 .new_mode = "100755",
                 .old_id = from,
                 .new_id = to,
                 .hunks = {}});
  CHECK(one_file(file_with("a/x b/x", index_line(std::string(39, '1'), new_id, ""))) ==
        std::nullopt);
  CHECK(one_file(file_with("a/x b/x", index_line(std::string(41, '1'), new_id, ""))) ==
        std::nullopt);
  CHECK(one_file(file_with("a/x b/x", index_line(old_id, std::string(65, '2'), ""))) ==
        std::nullopt);
  CHECK(one_file(file_with("a/x b/x", index_line(old_id, std::string(39, '2') + "x", ""))) ==
        std::nullopt);
  CHECK(one_file(file_with("a/x b/x", index_line(old_id, std::string(39, '2') + "A", ""))) ==
        std::nullopt);
  CHECK(one_file(file_with("a/x b/x", "index " + std::string(old_id) + std::string(new_id) +
                                          "\n")) == std::nullopt);
  CHECK(one_file(file_with("a/x b/x", "index " + std::string(old_id) + ".x" + std::string(new_id) +
                                          "\n")) == std::nullopt);
  CHECK(one_file(file_with("a/x b/x", index_line(old_id, new_id, " 100600"))) == std::nullopt);
  CHECK(one_file(file_with("a/x b/x", "new file mode 100600\n")) == std::nullopt);
  CHECK(one_file(file_with("a/x b/x", "new file mode \n")) == std::nullopt);
  CHECK(one_file(file_with("a/x b/x", "deleted file mode 10064\n")) == std::nullopt);
}

TEST_CASE("a hunk header with a bad count or shape is unreadable") {
  CHECK(hunks_of("@@ -1,x +1 @@\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 +1,x @@\n-a\n") == std::nullopt);
  CHECK(hunks_of("@@ -1, +1 @@\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -,1 +1 @@\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -1/ +1 @@\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -4294967296 +1 @@\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 +1\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 1 @@\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -12 @@\n-a\n+b\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 +1 @@\n-a\n+b\n@@ -1 +1\n") == std::nullopt);
}

TEST_CASE("hunk lines that do not match the counts or kinds are unreadable") {
  CHECK(hunks_of("@@ -1,2 +1,2 @@\n a\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 +1 @@\n-a\n+b\n+c\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 +1 @@\n-a\n-b\n+c\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 +1 @@\n-a\n+b\nx+c\n") == std::nullopt);
  CHECK(hunks_of("@@ -1 +1 @@\n-a\n+b\n\n") == std::nullopt);
  CHECK(hunks_of("-a\n@@ -1 +1 @@\n-a\n+b\n") == std::nullopt);
}
}
