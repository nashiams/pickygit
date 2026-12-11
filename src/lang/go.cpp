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
  const Tree tree = parse(grammar, without_unclosed_comments(text));
  std::vector<std::string> found;
  for (const Found& item : nodes_of(tree, forms)) {
    const TSNode path = field(item.node, "path");
    if (!broken(path)) {
      found.push_back(inside_quotes(path, text));
    }
  }
  return found;
}
}
