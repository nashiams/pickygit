#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms = std::to_array<std::string_view>({"mod_item", "use_declaration"});

struct UseTree {
  TSNode node;
  std::string prefix;
};

std::string joined(const std::string& prefix, const std::string& name) {
  return prefix.empty() ? name : prefix + "::" + name;
}

void add_leaf(const UseTree& tree, std::string_view text, std::vector<std::string>& paths) {
  const TSNode path = is(tree.node, "use_as_clause") || is(tree.node, "use_wildcard")
                          ? ts_node_named_child(tree.node, 0)
                          : tree.node;
  if (is(path, "self")) {
    paths.push_back(tree.prefix);
  } else if (is(path, "identifier") || is(path, "scoped_identifier")) {
    paths.push_back(joined(tree.prefix, text_of(path, text)));
  }
}

std::vector<std::string> use_paths(TSNode argument, std::string_view text) {
  std::vector<std::string> paths;
  std::vector<UseTree> work{UseTree{.node = argument, .prefix = ""}};
  for ([[maybe_unused]] const std::uint32_t step :
       std::views::iota(std::uint32_t{}, ts_node_descendant_count(argument))) {
    if (work.empty()) {
      break;
    }
    const UseTree tree = work.back();
    work.pop_back();
    if (is(tree.node, "scoped_use_list")) {
      work.push_back(
          UseTree{.node = field(tree.node, "list"),
                  .prefix = joined(tree.prefix, text_of(field(tree.node, "path"), text))});
    } else if (is(tree.node, "use_list")) {
      for (const std::uint32_t at :
           std::views::iota(std::uint32_t{}, ts_node_named_child_count(tree.node)) |
               std::views::reverse) {
        work.push_back(UseTree{.node = ts_node_named_child(tree.node, at), .prefix = tree.prefix});
      }
    } else {
      add_leaf(tree, text, paths);
    }
  }
  std::erase_if(paths, [](const std::string& path) { return !path.starts_with("crate::"); });
  return paths;
}

bool has_path_attribute(TSNode item, std::string_view text) {
  bool path = false;
  TSNode before = ts_node_prev_named_sibling(item);
  for ([[maybe_unused]] const std::uint32_t step :
       std::views::iota(std::uint32_t{}, ts_node_named_child_count(ts_node_parent(item)))) {
    if (is(before, "attribute_item")) {
      path =
          path || text_of(ts_node_named_child(ts_node_named_child(before, 0), 0), text) == "path";
    } else if (!is(before, "line_comment") && !is(before, "block_comment")) {
      break;
    }
    before = ts_node_prev_named_sibling(before);
  }
  return path;
}
}

std::vector<std::string> rust_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  std::uint32_t inline_end = 0;
  for (const TSNode node : nodes_of(tree, forms)) {
    if (is(node, "use_declaration")) {
      const std::vector<std::string> paths = use_paths(field(node, "argument"), text);
      found.insert(found.end(), paths.begin(), paths.end());
    } else if (!ts_node_is_null(field(node, "body"))) {
      inline_end = std::max(inline_end, ts_node_end_byte(node));
    } else if (ts_node_start_byte(node) >= inline_end && !has_path_attribute(node, text)) {
      found.push_back("mod " + text_of(field(node, "name"), text));
    }
  }
  return found;
}
}
