#include <tree_sitter/api.h>
#include <tree_sitter/tree-sitter-cpp.h>
#include <tree_sitter/tree-sitter-go.h>
#include <tree_sitter/tree-sitter-python.h>
#include <tree_sitter/tree-sitter-rust.h>
#include <tree_sitter/tree-sitter-tsx.h>
#include <tree_sitter/tree-sitter-typescript.h>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

using Grammar =
    std::unique_ptr<const TSLanguage, decltype([](auto grammar) { ts_language_delete(grammar); })>;

constexpr std::array tsx_tests{TestName{.suffix = ".spec.tsx"}, TestName{.suffix = ".test.tsx"}};

constexpr std::array module_tests{TestName{.suffix = ".spec.mts"}, TestName{.suffix = ".test.mts"},
                                  TestName{.suffix = ".spec.cts"}, TestName{.suffix = ".test.cts"}};

constexpr std::array js_tests{TestName{.suffix = ".spec.js"},  TestName{.suffix = ".test.js"},
                              TestName{.suffix = ".spec.jsx"}, TestName{.suffix = ".test.jsx"},
                              TestName{.suffix = ".spec.mjs"}, TestName{.suffix = ".test.mjs"},
                              TestName{.suffix = ".spec.cjs"}, TestName{.suffix = ".test.cjs"}};

std::string_view extension_of(std::string_view path) {
  return path.substr(std::min(path.rfind('.'), path.size()));
}

auto reader_for(const std::vector<lang_detail::Reader>& readers, std::string_view path) {
  return std::ranges::find_if(readers,
                              [extension = extension_of(path)](const lang_detail::Reader& reader) {
                                return std::ranges::contains(reader.row.extensions, extension);
                              });
}
}

Languages::Languages(std::span<const Row> rows) {
  for (const Row& row : rows) {
    readers_.push_back(lang_detail::compiled(row));
  }
}

Languages::~Languages() = default;

std::optional<Language> Languages::language_of(std::string_view path) const {
  const auto found = reader_for(readers_, path);
  if (found == readers_.end()) {
    return std::nullopt;
  }
  Language language{.modules = found->row.modules, .extensions = {}, .tests = {}};
  for (const lang_detail::Reader& reader : readers_) {
    if (reader.row.modules == language.modules) {
      language.extensions.insert(language.extensions.end(), reader.row.extensions.begin(),
                                 reader.row.extensions.end());
      language.tests.insert(language.tests.end(), reader.row.tests.begin(), reader.row.tests.end());
    }
  }
  return language;
}

std::optional<Code> Languages::code_of(std::string_view path, std::string_view text) const {
  const auto found = reader_for(readers_, path);
  if (found == readers_.end()) {
    return std::nullopt;
  }
  return Code{.modules = found->row.modules, .imports = lang_detail::imports_of(*found, text)};
}

std::optional<std::vector<Import>> Languages::imports_of(std::string_view path,
                                                         std::string_view text) const {
  const std::optional<Code> code = code_of(path, text);
  if (!code) {
    return std::nullopt;
  }
  const std::optional<Language> language = language_of(path);
  std::vector<Import> imports;
  for (const std::string& import : code->imports) {
    for (Import& candidate : candidates(*language, path, import)) {
      imports.push_back(std::move(candidate));
    }
  }
  return imports;
}

std::span<const Row> language_rows() {
  static const Grammar cpp(tree_sitter_cpp());
  static const Grammar go(tree_sitter_go());
  static const Grammar python(tree_sitter_python());
  static const Grammar rust(tree_sitter_rust());
  static const Grammar tsx(tree_sitter_tsx());
  static const Grammar typescript(tree_sitter_typescript());
  static const std::array rows{
      Row{.modules = Modules::script,
          .extensions = {".ts"},
          .tests = {{.suffix = ".spec.ts"}, {.suffix = ".test.ts"}},
          .grammar = *typescript,
          .query = typescript_query,
          .defused = true},
      Row{.modules = Modules::script,
          .extensions = {".tsx"},
          .tests = {tsx_tests.begin(), tsx_tests.end()},
          .grammar = *tsx,
          .query = typescript_query,
          .defused = true},
      Row{.modules = Modules::script,
          .extensions = {".mts", ".cts"},
          .tests = {module_tests.begin(), module_tests.end()},
          .grammar = *typescript,
          .query = typescript_query,
          .defused = true},
      Row{.modules = Modules::script,
          .extensions = {".js", ".jsx", ".mjs", ".cjs"},
          .tests = {js_tests.begin(), js_tests.end()},
          .grammar = *tsx,
          .query = typescript_query,
          .defused = true},
      Row{.modules = Modules::include,
          .extensions = {".cpp", ".hpp", ".h", ".cc", ".cxx", ".ipp"},
          .tests = {{.suffix = "_test.cpp"}, {.suffix = ".test.cpp"}},
          .grammar = *cpp,
          .query = cpp_query,
          .defused = true},
      Row{.modules = Modules::crate,
          .extensions = {".rs"},
          .grammar = *rust,
          .query = rust_query,
          .defused = false,
          .raw = "r#"},
      Row{.modules = Modules::dotted,
          .extensions = {".py"},
          .tests = {{.prefix = "test_"}, {.suffix = "_test.py"}},
          .grammar = *python,
          .query = python_query,
          .defused = false},
      Row{.modules = Modules::folder,
          .extensions = {".go"},
          .tests = {{.suffix = "_test.go"}},
          .grammar = *go,
          .query = go_query,
          .defused = true},
  };
  return rows;
}

const Languages& languages() {
  static const Languages table(language_rows());
  return table;
}
}
