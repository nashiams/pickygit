#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
Import python_candidates(std::string_view importer, std::string_view module) {
  const std::size_t dots = std::min(module.find_first_not_of('.'), module.size());
  std::string path(module.substr(dots));
  std::ranges::replace(path, '.', '/');
  if (dots == 0) {
    return {Candidate{.suffix = true, .text = path + ".py"},
            Candidate{.suffix = true, .text = path + "/__init__.py"}};
  }
  std::string climb;
  for ([[maybe_unused]] const std::size_t up :
       std::views::iota(std::size_t{}, dots) | std::views::drop(1)) {
    climb += "../";
  }
  const std::optional<std::string> folder = resolve(importer, climb + path);
  if (!folder) {
    return {};
  }
  return {Candidate{.suffix = false, .text = *folder + ".py"},
          Candidate{.suffix = false, .text = *folder + "/__init__.py"}};
}
}
