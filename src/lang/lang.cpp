#include <tree_sitter/api.h>
#include <tree_sitter/tree-sitter-cpp.h>
#include <tree_sitter/tree-sitter-go.h>
#include <tree_sitter/tree-sitter-python.h>
#include <tree_sitter/tree-sitter-rust.h>
#include <tree_sitter/tree-sitter-tsx.h>
#include <tree_sitter/tree-sitter-typescript.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "core/imports/imports.hpp"
#include "lang/lang.hpp"
#include "syntax.hpp"

namespace pickygit {
namespace lang_detail {
namespace {
struct ParserFree {
  void operator()(auto parser) const { ts_parser_delete(parser); }
};

class Cursor {
 public:
  explicit Cursor(TSNode root) : cursor_(ts_tree_cursor_new(root)) {}
  Cursor(const Cursor&) = delete;
  Cursor& operator=(const Cursor&) = delete;
  ~Cursor() { ts_tree_cursor_delete(&cursor_); }

  TSNode at(std::uint32_t descendant) {
    ts_tree_cursor_goto_descendant(&cursor_, descendant);
    return ts_tree_cursor_current_node(&cursor_);
  }

 private:
  TSTreeCursor cursor_;
};
}

Tree parse(const TSLanguage& grammar, std::string_view text) {
  const std::unique_ptr<TSParser, ParserFree> parser(ts_parser_new());
  PICKYGIT_ASSERT(ts_parser_set_language(parser.get(), &grammar));
  return Tree(ts_parser_parse_string(parser.get(), nullptr, text.data(),
                                     static_cast<std::uint32_t>(text.size())));
}

std::vector<TSNode> nodes_of(const Tree& tree, std::span<const std::string_view> types) {
  const TSNode root = ts_tree_root_node(tree.get());
  Cursor cursor(root);
  std::vector<TSNode> found;
  std::uint32_t resume = 0;
  for (const std::uint32_t at : std::views::iota(std::uint32_t{}, ts_node_descendant_count(root))) {
    if (at < resume) {
      continue;
    }
    const TSNode node = cursor.at(at);
    if (ts_node_is_error(node)) {
      resume = at + ts_node_descendant_count(node);
    } else if (std::ranges::contains(types, std::string_view(ts_node_type(node)))) {
      found.push_back(node);
    }
  }
  return found;
}

bool is(TSNode node, std::string_view type) {
  return !ts_node_is_null(node) && std::string_view(ts_node_type(node)) == type;
}

bool spells(TSNode node, std::string_view text, std::string_view word) {
  const std::uint32_t start = ts_node_start_byte(node);
  return text.substr(start, ts_node_end_byte(node) - start) == word;
}

TSNode field(TSNode node, std::string_view name) {
  return ts_node_child_by_field_name(node, name.data(), static_cast<std::uint32_t>(name.size()));
}

std::string text_of(TSNode node, std::string_view text) {
  if (ts_node_is_null(node)) {
    return {};
  }
  const std::uint32_t start = ts_node_start_byte(node);
  return std::string(text.substr(start, ts_node_end_byte(node) - start));
}

std::string inside_quotes(TSNode node, std::string_view text) {
  std::string inside;
  for (const std::uint32_t at :
       std::views::iota(std::uint32_t{}, ts_node_named_child_count(node))) {
    inside += text_of(ts_node_named_child(node, at), text);
  }
  return inside;
}
}

namespace {
constexpr auto typescript_extensions = std::to_array<std::string_view>({".ts", ".mts", ".cts"});
constexpr auto tsx_extensions =
    std::to_array<std::string_view>({".tsx", ".jsx", ".js", ".mjs", ".cjs"});
constexpr auto cpp_extensions =
    std::to_array<std::string_view>({".cpp", ".hpp", ".h", ".cc", ".cxx", ".ipp"});
constexpr auto rust_extensions = std::to_array<std::string_view>({".rs"});
constexpr auto python_extensions = std::to_array<std::string_view>({".py"});
constexpr auto go_extensions = std::to_array<std::string_view>({".go"});

bool ends_with_any(std::string_view path, std::span<const std::string_view> extensions) {
  return std::ranges::any_of(
      extensions, [path](std::string_view extension) { return path.ends_with(extension); });
}
}

std::optional<Code> code_of(std::string_view path, std::string_view text) {
  if (ends_with_any(path, typescript_extensions)) {
    return Code{.language = Language::typescript,
                .imports = lang_detail::typescript_imports(*tree_sitter_typescript(), text)};
  }
  if (ends_with_any(path, tsx_extensions)) {
    return Code{.language = Language::typescript,
                .imports = lang_detail::typescript_imports(*tree_sitter_tsx(), text)};
  }
  if (ends_with_any(path, cpp_extensions)) {
    return Code{.language = Language::cpp,
                .imports = lang_detail::cpp_imports(*tree_sitter_cpp(), text)};
  }
  if (ends_with_any(path, rust_extensions)) {
    return Code{.language = Language::rust,
                .imports = lang_detail::rust_imports(*tree_sitter_rust(), text)};
  }
  if (ends_with_any(path, python_extensions)) {
    return Code{.language = Language::python,
                .imports = lang_detail::python_imports(*tree_sitter_python(), text)};
  }
  if (ends_with_any(path, go_extensions)) {
    return Code{.language = Language::go,
                .imports = lang_detail::go_imports(*tree_sitter_go(), text)};
  }
  return std::nullopt;
}
}
