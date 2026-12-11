#include <tree_sitter/api.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto forms = std::to_array<std::string_view>({"preproc_include", "preproc_call"});

std::string include_of(TSNode node, std::string_view text) {
  const TSNode path = field(node, "path");
  if (is(path, "string_literal") || is(path, "system_lib_string")) {
    return broken(path) ? std::string() : text_of(path, text);
  }
  std::string directive = text_of(field(node, "directive"), text);
  std::erase_if(directive, [](char letter) { return letter == ' ' || letter == '\t'; });
  std::string argument = text_of(field(node, "argument"), text);
  argument.erase(argument.find_last_not_of(" \t\r") + 1);
  const bool quoted = argument.starts_with('"') && argument.ends_with('"');
  const bool angled = argument.starts_with('<') && argument.ends_with('>');
  return directive == "#include" && argument.size() > 1 && (quoted || angled) ? argument
                                                                              : std::string();
}
}

std::vector<std::string> cpp_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  for (const Found& item : nodes_of(tree, forms)) {
    std::string include = include_of(item.node, text);
    if (!include.empty()) {
      found.push_back(std::move(include));
    }
  }
  return found;
}
}
