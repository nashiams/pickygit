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
constexpr auto forms = std::to_array<std::string_view>(
    {"import_statement", "export_statement", "import_require_clause", "call_expression"});

TSNode first_named(TSNode node) {
  for (const std::uint32_t at :
       std::views::iota(std::uint32_t{}, ts_node_named_child_count(node))) {
    const TSNode child = ts_node_named_child(node, at);
    if (!ts_node_is_extra(child)) {
      return child;
    }
  }
  return TSNode{};
}

TSNode source_of(Cursor& cursor, const Found& item, std::string_view text) {
  const TSNode node = item.node;
  if (is(node, "call_expression")) {
    const TSNode function = field(node, "function");
    return spells(function, text, "require") || spells(function, text, "import")
               ? first_named(field(node, "arguments"))
               : TSNode{};
  }
  const TSNode alias = field(node, "declaration");
  if (is(alias, "import_alias") && broken(alias) &&
      spells(ts_node_named_child(alias, 1), text, "require")) {
    cursor.at(item.index);
    const TSNode statement = cursor.next();
    return is(statement, "expression_statement") ? first_named(ts_node_named_child(statement, 0))
                                                 : TSNode{};
  }
  return field(node, "source");
}
}

std::vector<std::string> typescript_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  Cursor cursor(ts_tree_root_node(tree.get()));
  for (const Found& item : nodes_of(tree, forms)) {
    const TSNode source = source_of(cursor, item, text);
    if (is(source, "string") && !broken(source)) {
      found.push_back(inside_quotes(source, text));
    }
  }
  return found;
}
}
