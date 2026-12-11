#include <tree_sitter/api.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms = std::to_array<std::string_view>({"preproc_include"});
}

std::vector<std::string> cpp_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  for (const Found& item : nodes_of(tree, forms)) {
    const TSNode path = field(item.node, "path");
    if ((is(path, "string_literal") || is(path, "system_lib_string")) && !broken(path)) {
      found.push_back(text_of(path, text));
    }
  }
  return found;
}
}
