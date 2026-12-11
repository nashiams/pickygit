#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <cstddef>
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
  for (const TSNode part : children_of(name)) {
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
  std::string from;
  for (const TSNode part : children_of(module)) {
    if (is(part, "import_prefix")) {
      from.append(static_cast<std::size_t>(std::ranges::count(text_of(part, text), '.')), '.');
    }
    from += dotted(part, text);
  }
  return from;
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
    for (const TSNode child : children_of(item.node)) {
      const TSNode name = is(child, "aliased_import") ? field(child, "name") : child;
      if (is(name, "dotted_name") && !broken(name)) {
        names += (names.empty() ? "" : ",") + dotted(name, text);
      } else if (is(child, "wildcard_import")) {
        found.push_back(from);
      }
    }
    if (!names.empty()) {
      found.push_back(from + names);
    }
  }
  return found;
}
}
