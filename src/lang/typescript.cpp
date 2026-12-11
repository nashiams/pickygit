#include <tree_sitter/api.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms = std::to_array<std::string_view>({"import_statement", "export_statement",
                                                        "import_require_clause", "call_expression",
                                                        "expression_statement"});

bool split_require(TSNode statement, std::string_view text) {
  const TSNode alias =
      is(statement, "export_statement") ? field(statement, "declaration") : TSNode{};
  TSNode last{};
  for (const TSNode child :
       is(alias, "import_alias") ? children_of(alias) : std::vector<TSNode>{}) {
    if (is(child, ";") && !ts_node_is_missing(child)) {
      return false;
    }
    last = ts_node_is_named(child) && !ts_node_is_extra(child) ? child : last;
  }
  return text_of(last, text) == "require";
}

TSNode source_of(const Found& item, std::string_view text) {
  if (is(item.node, "call_expression")) {
    const std::string function = text_of(field(item.node, "function"), text);
    return function == "require" || function == "import"
               ? first_named(field(item.node, "arguments"))
               : TSNode{};
  }
  if (is(item.node, "expression_statement")) {
    return split_require(item.previous, text) ? first_named(first_named(item.node)) : TSNode{};
  }
  return field(item.node, "source");
}
}

std::vector<std::string> typescript_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, without_unclosed_comments(text));
  std::vector<std::string> found;
  for (const Found& item : nodes_of(tree, forms)) {
    const TSNode source = source_of(item, text);
    if (is(source, "string") && !broken(source)) {
      found.push_back(inside_quotes(source, text));
    }
  }
  return found;
}
}
