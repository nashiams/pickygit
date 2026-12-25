#include <tree_sitter/api.h>
#include <tree_sitter/tree-sitter-cpp.h>
#include <tree_sitter/tree-sitter-go.h>
#include <tree_sitter/tree-sitter-python.h>
#include <tree_sitter/tree-sitter-rust.h>
#include <tree_sitter/tree-sitter-tsx.h>
#include <tree_sitter/tree-sitter-typescript.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

#include "core/imports/imports.hpp"
#include "lang/lang.hpp"
#include "syntax.hpp"

namespace pickygit {
namespace {
constexpr std::string_view cpp_query = R"query(
(preproc_include path: [(string_literal) (system_lib_string)] @text)
(preproc_call) @reparse)query";

constexpr std::string_view go_query = R"query((import_spec path: (_) @string))query";

constexpr std::string_view python_query = R"query(
(import_statement name: [(dotted_name) @name (aliased_import name: (dotted_name) @name)])
(import_from_statement module_name: [(dotted_name) (relative_import (dotted_name))] @name)
(import_from_statement module_name: (relative_import . (import_prefix) .) @name
  name: [(dotted_name) @name (aliased_import name: (dotted_name) @name)])
(import_from_statement module_name: (relative_import . (import_prefix) .) @name
  (wildcard_import)))query";

constexpr std::string_view rust_query = R"query(
(use_declaration argument: (_) @name)
(use_list) @list
(use_as_clause "as" @drop alias: (_) @drop)
((mod_item !body name: (_) @name) @_mod (#set! prefix "mod "))
(mod_item body: (declaration_list (mod_item) @skip))
((attribute_item (attribute . (identifier) @_name)) @skip (#eq? @_name "path"))
((attribute_item) @attached . [(line_comment) (block_comment)]* .
  [(attribute_item) (mod_item)] @to))query";

constexpr std::string_view typescript_query = R"query(
(import_statement source: (string) @string)
(export_statement source: (string) @string)
(import_require_clause source: (string) @string)
(call_expression function: (import)
  arguments: (arguments . [(string) @string ((comment)+ . (string) @string)]))
((call_expression function: (identifier) @_call
  arguments: (arguments . [(string) @string ((comment)+ . (string) @string)]))
  (#eq? @_call "require"))
((export_statement declaration: (import_alias (identifier) @_call . (comment)* . ";"? @_end .))
  . (comment)* .
  (expression_statement
    (parenthesized_expression . [(string) @string ((comment)+ . (string) @string)]))
  (#eq? @_call "require") (#not-eq? @_end ";")))query";
}

std::optional<Code> code_of(std::string_view path, std::string_view text) {
  static const std::array<lang_detail::Reader, 6> readers{
      lang_detail::compiled(Language::typescript, {".ts", ".mts", ".cts"},
                            *tree_sitter_typescript(), typescript_query, true),
      lang_detail::compiled(Language::typescript, {".tsx", ".jsx", ".js", ".mjs", ".cjs"},
                            *tree_sitter_tsx(), typescript_query, true),
      lang_detail::compiled(Language::cpp, {".cpp", ".hpp", ".h", ".cc", ".cxx", ".ipp"},
                            *tree_sitter_cpp(), cpp_query, true),
      lang_detail::compiled(Language::rust, {".rs"}, *tree_sitter_rust(), rust_query, false, "r#"),
      lang_detail::compiled(Language::python, {".py"}, *tree_sitter_python(), python_query, false),
      lang_detail::compiled(Language::go, {".go"}, *tree_sitter_go(), go_query, true),
  };
  const std::string_view extension = path.substr(std::min(path.rfind('.'), path.size()));
  for (const lang_detail::Reader& reader : readers) {
    if (std::ranges::contains(reader.extensions, extension)) {
      return Code{.language = reader.language, .imports = lang_detail::imports_of(reader, text)};
    }
  }
  return std::nullopt;
}
}
