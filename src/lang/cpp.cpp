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

std::string path_of(TSNode node, std::string_view text) {
  const TSNode path = field(node, "path");
  const bool named = is(path, "string_literal") || is(path, "system_lib_string");
  return named && !broken(path) ? text_of(path, text) : std::string();
}

std::string include_of(const TSLanguage& grammar, TSNode node, std::string_view text) {
  if (is(node, "preproc_include")) {
    return path_of(node, text);
  }
  std::string directive = text_of(field(node, "directive"), text);
  std::erase_if(directive, [](char letter) { return letter == ' ' || letter == '\t'; });
  if (directive != "#include") {
    return {};
  }
  const std::string line = "#include " + text_of(field(node, "argument"), text) + '\n';
  const Tree alone = parse(grammar, without_unclosed_comments(line));
  const TSNode include = ts_node_child(ts_tree_root_node(alone.get()), 0);
  return is(include, "preproc_include") ? path_of(include, line) : std::string();
}
}

std::vector<std::string> cpp_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, without_unclosed_comments(text));
  std::vector<std::string> found;
  for (const Found& item : nodes_of(tree, forms)) {
    std::string include = include_of(grammar, item.node, text);
    if (!include.empty()) {
      found.push_back(std::move(include));
    }
  }
  return found;
}
}
