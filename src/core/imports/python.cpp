#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
std::vector<Import> python_candidates(std::string_view importer, std::string_view text) {
  const std::size_t dots = std::min(text.find_first_not_of('.'), text.size());
  std::string climb;
  for ([[maybe_unused]] const std::size_t up :
       std::views::iota(std::size_t{}, dots) | std::views::drop(1)) {
    climb += "../";
  }
  const std::optional<std::string> base = resolve(importer, climb);
  if (!base) {
    return {};
  }
  const std::string_view names = text.substr(dots);
  std::vector<Import> found;
  std::size_t start = 0;
  for (const std::size_t at : std::views::iota(std::size_t{}, names.size() + 1)) {
    if (at < names.size() && names[at] != ',') {
      continue;
    }
    std::string path(names.substr(start, at - start));
    start = at + 1;
    std::ranges::replace(path, '.', '/');
    if (dots == 0) {
      found.push_back({Candidate{.match = Match::suffix, .text = path + ".py"},
                       Candidate{.match = Match::suffix, .text = path + "/__init__.py"}});
      continue;
    }
    const std::string folder = path.empty() || base->empty() ? *base + path : *base + "/" + path;
    found.push_back({Candidate{.match = Match::path, .text = folder + ".py"},
                     Candidate{.match = Match::path, .text = folder + "/__init__.py"}});
  }
  return found;
}
}
