#include <tree_sitter/api.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms = std::to_array<std::string_view>({"import_spec"});
}

std::vector<std::string> go_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  for (const TSNode node : nodes_of(tree, forms)) {
    found.push_back(inside_quotes(field(node, "path"), text));
  }
  return found;
}
}
