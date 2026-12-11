#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms = std::to_array<std::string_view>({"mod_item", "use_declaration"});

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
  for (const std::uint32_t at : std::views::iota(std::uint32_t{}, ts_node_child_count(node))) {
    const TSNode child = ts_node_child(node, at);
    if (!ts_node_eq(child, list) && ts_node_has_error(child)) {
      return true;
    }
  }
  return false;
}

std::string use_tree(TSNode argument, std::string_view text) {
  Cursor cursor(argument);
  std::string tree;
  std::uint32_t resume = 0;
  for (const std::uint32_t at :
       std::views::iota(std::uint32_t{}, ts_node_descendant_count(argument))) {
    if (at < resume) {
      continue;
    }
    const TSNode node = cursor.at(at);
    if (left_out(node)) {
      resume = at + ts_node_descendant_count(node);
    } else if (is(node, "as")) {
      resume = at + 2;
    } else if (ts_node_child_count(node) == 0) {
      tree += ts_node_is_named(node) ? word(node, text) : std::string(ts_node_type(node));
    }
  }
  return tree;
}

bool has_path_attribute(Cursor& cursor, std::uint32_t item, std::string_view text) {
  cursor.at(item);
  bool path = false;
  for ([[maybe_unused]] const std::uint32_t step : std::views::iota(std::uint32_t{}, item)) {
    const TSNode before = cursor.previous();
    if (is(before, "attribute_item")) {
      path =
          path || text_of(ts_node_named_child(ts_node_named_child(before, 0), 0), text) == "path";
    } else if (!is(before, "line_comment") && !is(before, "block_comment")) {
      break;
    }
  }
  return path;
}
}

std::vector<std::string> rust_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  Cursor cursor(ts_tree_root_node(tree.get()));
  std::uint32_t inline_end = 0;
  for (const auto& [node, index] : nodes_of(tree, forms)) {
    if (is(node, "use_declaration")) {
      std::string use = use_tree(field(node, "argument"), text);
      if (!use.empty()) {
        found.push_back(std::move(use));
      }
    } else if (!ts_node_is_null(field(node, "body"))) {
      inline_end = std::max(inline_end, ts_node_end_byte(node));
    } else if (ts_node_start_byte(node) >= inline_end && !has_path_attribute(cursor, index, text)) {
      found.push_back("mod " + word(field(node, "name"), text));
    }
  }
  return found;
}
}
