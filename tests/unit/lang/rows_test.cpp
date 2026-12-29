#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/imports/imports.hpp"
#include "core/plan/plan.hpp"
#include "lang/lang.hpp"

namespace pickygit {
namespace {
const Row& cpp_row() {
  return (language_rows() |
          std::views::filter([](const Row& row) { return row.modules == Modules::include; }))
      .front();
}

ChangedFile read(const Languages& table, const std::string& path, std::string_view text) {
  const std::optional<std::vector<Import>> imports = table.imports_of(path, text);
  return ChangedFile{
      .diff =
          FileDiff{.old_path = path, .new_path = path, .old_mode = "100644", .new_mode = "100644"},
      .code = imports.has_value(),
      .imports = imports.value_or(std::vector<Import>{}),
      .language = table.language_of(path),
      .old_language = table.language_of(path)};
}

std::size_t commits(const Languages& table) {
  const std::vector<ChangedFile> files{
      read(table, "lib/z_test.c", "#include \"z.c\"\nint main(void) { return z(); }\n"),
      read(table, "lib/z.c", "int z(void) { return 0; }\n")};
  return plan(files).commits.size();
}

std::optional<Code> code_with(std::string_view query) {
  const Languages table(std::vector{Row{.modules = Modules::include,
                                        .extensions = {".c"},
                                        .grammar = cpp_row().grammar,
                                        .query = query}});
  return table.code_of("a.c", "int x = f(a);\n");
}

std::string includes(std::size_t count) {
  std::string text;
  for (std::size_t at = 0; at < count; ++at) {
    text += "#include \"a" + std::to_string(at) + "\"\n";
  }
  return text + "/* " + std::string(4096, 'x') + " */\n";
}
}

TEST_CASE("a new language is one row: its files are read and its tests join the code they import") {
  std::vector<Row> rows(language_rows().begin(), language_rows().end());
  rows.push_back(Row{.modules = Modules::include,
                     .extensions = {".c"},
                     .tests = {{.suffix = "_test.c"}},
                     .grammar = cpp_row().grammar,
                     .query = cpp_row().query,
                     .defused = true});
  const Languages with_c(rows);
  CHECK(with_c.code_of("lib/z_test.c", "#include \"z.c\"\n") ==
        Code{.modules = Modules::include, .imports = {"\"z.c\""}});
  CHECK(languages().code_of("lib/z_test.c", "#include \"z.c\"\n") == std::nullopt);
  CHECK(commits(with_c) == 1);
  CHECK(commits(languages()) == 2);
}

TEST_CASE("a text capture keeps the source as written, and a name capture joins its tokens") {
  const Languages table(std::vector{Row{.modules = Modules::include,
                                        .extensions = {".c"},
                                        .grammar = cpp_row().grammar,
                                        .query = "(call_expression) @text"},
                                    Row{.modules = Modules::include,
                                        .extensions = {".h"},
                                        .grammar = cpp_row().grammar,
                                        .query = "(call_expression) @name"}});
  CHECK(table.code_of("a.c", "int x = f( a );\n") ==
        Code{.modules = Modules::include, .imports = {"f( a )"}});
  CHECK(table.code_of("a.h", "int x = f( a );\n") ==
        Code{.modules = Modules::include, .imports = {"f(a)"}});
}

TEST_CASE("a pattern can set its prefix before it tests a capture") {
  const Languages table(std::vector{
      Row{.modules = Modules::include,
          .extensions = {".c"},
          .grammar = cpp_row().grammar,
          .query = R"q(((preproc_include path: (string_literal (string_content) @_c) @text)
                    (#set! prefix "p:") (#not-eq? @_c "skip.h")))q"}});
  CHECK(table.code_of("a.c", "#include \"a.h\"\n#include \"skip.h\"\n") ==
        Code{.modules = Modules::include, .imports = {"p:\"a.h\""}});
}

TEST_CASE("a query with more matches than nodes times patterns gives no imports, fewer keeps all") {
  const std::string pairs = "(translation_unit (_) @_a (preproc_include path: (_) @text))";
  const std::string query = pairs + pairs;
  const Languages twice(std::vector{Row{.modules = Modules::include,
                                        .extensions = {".c"},
                                        .grammar = cpp_row().grammar,
                                        .query = query}});
  std::vector<std::string> kept;
  for (std::size_t at = 1; at < 13; ++at) {
    kept.insert(kept.end(), 2 * at, "\"a" + std::to_string(at) + "\"");
  }
  CHECK(twice.code_of("a.c", includes(13)) == Code{.modules = Modules::include, .imports = kept});
  CHECK(twice.code_of("a.c", includes(14)) == Code{.modules = Modules::include, .imports = {}});
}

TEST_CASE("a row whose query tree-sitter refuses is a bug" * doctest::skip()) {
  CHECK(!code_with("((("));
}

TEST_CASE("a row whose query captures a name the reader does not know is a bug" * doctest::skip()) {
  CHECK(!code_with("(call_expression) @foo"));
}

TEST_CASE("a row whose query uses a predicate the reader does not know is a bug" *
          doctest::skip()) {
  CHECK(!code_with("((identifier) @_x (#match? @_x \"y\"))"));
}
}
