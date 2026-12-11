#include <tree_sitter/api.h>

#include <array>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms =
    std::to_array<std::string_view>({"import_statement", "import_from_statement"});
}

std::vector<std::string> python_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  for (const TSNode node : nodes_of(tree, forms)) {
    const std::string from = text_of(field(node, "module_name"), text);
    if (!from.empty() && !from.ends_with('.')) {
      found.push_back(from);
      continue;
    }
    for (const std::uint32_t at :
         std::views::iota(std::uint32_t{}, ts_node_named_child_count(node))) {
      const TSNode child = ts_node_named_child(node, at);
      const TSNode name = is(child, "aliased_import") ? field(child, "name") : child;
      if (is(name, "dotted_name")) {
        found.push_back(from + text_of(name, text));
      }
    }
  }
  return found;
}
}
