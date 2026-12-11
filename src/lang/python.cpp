#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <cstddef>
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

std::string dotted(TSNode name, std::string_view text) {
  std::string joined;
  if (!is(name, "dotted_name")) {
    return joined;
  }
  for (const std::uint32_t at :
       std::views::iota(std::uint32_t{}, ts_node_named_child_count(name))) {
    const TSNode part = ts_node_named_child(name, at);
    if (is(part, "identifier")) {
      joined += (joined.empty() ? "" : ".") + text_of(part, text);
    }
  }
  return joined;
}

std::string from_of(TSNode module, std::string_view text) {
  if (!is(module, "relative_import")) {
    return dotted(module, text);
  }
  const std::string prefix = text_of(ts_node_named_child(module, 0), text);
  return std::string(static_cast<std::size_t>(std::ranges::count(prefix, '.')), '.') +
         dotted(ts_node_named_child(module, 1), text);
}
}

std::vector<std::string> python_imports(const TSLanguage& grammar, std::string_view text) {
  const Tree tree = parse(grammar, text);
  std::vector<std::string> found;
  for (const Found& item : nodes_of(tree, forms)) {
    const TSNode module = field(item.node, "module_name");
    if (broken(module)) {
      continue;
    }
    const std::string from = from_of(module, text);
    if (!from.empty() && !from.ends_with('.')) {
      found.push_back(from);
      continue;
    }
    std::string names;
    for (const std::uint32_t at :
         std::views::iota(std::uint32_t{}, ts_node_named_child_count(item.node))) {
      const TSNode child = ts_node_named_child(item.node, at);
      const TSNode name = is(child, "aliased_import") ? field(child, "name") : child;
      if (is(name, "dotted_name") && !broken(name)) {
        names += (names.empty() ? "" : ",") + dotted(name, text);
      }
    }
    if (!names.empty()) {
      found.push_back(from + names);
    }
  }
  return found;
}
}
