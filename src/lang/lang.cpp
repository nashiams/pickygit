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
}

Tree parse(const TSLanguage& grammar, std::string_view text) {
  const std::unique_ptr<TSParser, ParserFree> parser(ts_parser_new());
  PICKYGIT_ASSERT(ts_parser_set_language(parser.get(), &grammar));
  return Tree(ts_parser_parse_string(parser.get(), nullptr, text.data(),
                                     static_cast<std::uint32_t>(text.size())));
}

std::vector<Found> nodes_of(const Tree& tree, std::span<const std::string_view> types) {
  const TSNode root = ts_tree_root_node(tree.get());
  std::vector<Found> found;
  Cursor(root).walk([&found, types, root](TSNode node, TSNode previous) {
    if (std::ranges::contains(types, std::string_view(ts_node_type(node)))) {
      found.push_back(Found{.node = node, .previous = previous});
    }
    return !ts_node_is_extra(node) && (!ts_node_is_error(node) || ts_node_eq(node, root));
  });
  return found;
}

std::vector<TSNode> children_of(TSNode node) {
  std::vector<TSNode> children;
  if (!ts_node_is_null(node)) {
    Cursor(node).walk([&children, node](TSNode child, TSNode) {
      const bool parent = ts_node_eq(child, node);
      if (!parent) {
        children.push_back(child);
      }
      return parent;
    });
  }
  return children;
}

TSNode first_named(TSNode node) {
  const std::vector<TSNode> children = children_of(node);
  const auto named = std::ranges::find_if(
      children, [](TSNode child) { return ts_node_is_named(child) && !ts_node_is_extra(child); });
  return named == children.end() ? TSNode{} : *named;
}

bool is(TSNode node, std::string_view type) {
  return !ts_node_is_null(node) && std::string_view(ts_node_type(node)) == type;
}

bool broken(TSNode node) { return !ts_node_is_null(node) && ts_node_has_error(node); }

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
  for (const TSNode child : children_of(node)) {
    inside += ts_node_is_named(child) ? text_of(child, text) : std::string();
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
