#include <tree_sitter/api.h>

#include <array>
#include <cstddef>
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
  const std::string argument = text_of(field(node, "argument"), text);
  const bool angled = argument.starts_with('<');
  const std::size_t close = angled || argument.starts_with('"')
                                ? argument.find(angled ? '>' : '"', 1)
                                : std::string::npos;
  const std::size_t end = close == std::string::npos ? 0 : close + 1;
  const std::string_view rest = std::string_view(argument).substr(end);
  const std::size_t after = rest.find_first_not_of(" \t\r");
  const bool clean = after == std::string_view::npos || rest.substr(after).starts_with("//");
  return directive == "#include" && clean ? argument.substr(0, end) : std::string();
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
