#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms =
    std::to_array<std::string_view>({"mod_item", "use_declaration", "attribute_item"});

std::string word(TSNode node, std::string_view text) {
  const std::string written = text_of(node, text);
  return written.starts_with("r#") ? written.substr(2) : written;
}

bool left_out(TSNode node) {
  if (is(node, "use_list")) {
    return false;
  }
  if (!is(node, "scoped_use_list")) {
    return ts_node_is_extra(node) || (ts_node_is_named(node) && ts_node_has_error(node));
  }
  const TSNode list = field(node, "list");
  return std::ranges::any_of(children_of(node), [list](TSNode child) {
    return !ts_node_eq(child, list) && ts_node_has_error(child);
  });
}

std::string use_tree(TSNode argument, std::string_view text) {
  std::string tree;
  Cursor(argument).walk([&tree, text](TSNode node, TSNode previous) {
    if (left_out(node) || is(node, "as") || is(previous, "as")) {
      return false;
    }
    if (ts_node_child_count(node) == 0) {
      tree += ts_node_is_named(node) ? word(node, text) : std::string(ts_node_type(node));
    }
    return true;
  });
  return tree;
}
}

std::vector<std::string> rust_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  std::uint32_t inline_end = 0;
  TSNode attribute{};
  bool path = false;
  for (const auto& [node, previous] : nodes_of(tree, forms)) {
    const bool attributed = path && ts_node_eq(previous, attribute);
    if (is(node, "attribute_item")) {
      path = attributed || text_of(first_named(first_named(node)), text) == "path";
      attribute = node;
    } else if (is(node, "use_declaration")) {
      std::string use = use_tree(field(node, "argument"), text);
      if (!use.empty()) {
        found.push_back(std::move(use));
      }
    } else if (!ts_node_is_null(field(node, "body"))) {
      inline_end = std::max(inline_end, ts_node_end_byte(node));
    } else if (ts_node_start_byte(node) >= inline_end && !attributed) {
      found.push_back("mod " + word(field(node, "name"), text));
    }
  }
  return found;
}
}
