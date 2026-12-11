#include <tree_sitter/api.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms = std::to_array<std::string_view>(
    {"import_statement", "export_statement", "import_require_clause", "call_expression"});

TSNode source_of(TSNode node, std::string_view text) {
  if (!is(node, "call_expression")) {
    return field(node, "source");
  }
  const TSNode function = field(node, "function");
  if (spells(function, text, "require") || spells(function, text, "import")) {
    return ts_node_named_child(field(node, "arguments"), 0);
  }
  return TSNode{};
}
}

std::vector<std::string> typescript_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  for (const TSNode node : nodes_of(tree, forms)) {
    const TSNode source = source_of(node, text);
    if (is(source, "string")) {
      found.push_back(inside_quotes(source, text));
    }
  }
  return found;
}
}
