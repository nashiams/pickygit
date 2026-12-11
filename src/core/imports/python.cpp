#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
namespace {
std::vector<std::string> modules_of(std::string_view names) {
  std::vector<std::string> modules;
  std::size_t start = 0;
  for (const std::size_t at : std::views::iota(std::size_t{}, names.size() + 1)) {
    if (at < names.size() && names[at] != ',') {
      continue;
    }
    modules.emplace_back(names.substr(start, at - start));
    std::ranges::replace(modules.back(), '.', '/');
    start = at + 1;
  }
  return modules;
}
}

void relative_matches(Keys paths, std::string_view text, Matched& matched) {
  const std::size_t slash = text.rfind('/');
  const std::string_view folder = text.substr(0, slash);
  const Keys within = narrowed(paths, folder);
  for (const std::string& module : modules_of(text.substr(slash + 1))) {
    const Keys named =
        narrowed(folder.empty() || module.empty() ? within : narrowed(within, "/"), module);
    const std::span<const PathKey> file =
        module.empty() ? std::span<const PathKey>() : whole(narrowed(named, ".py"));
    const std::string_view init = folder.empty() && module.empty() ? "__init__.py" : "/__init__.py";
    matched.take(file.empty() ? whole(narrowed(named, init)) : file);
  }
}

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
  if (dots > 0) {
    return {{Candidate{.match = Match::relative,
                       .text = *base + "/" + std::string(text.substr(dots))}}};
  }
  std::vector<Import> found;
  for (const std::string& module : modules_of(text)) {
    found.push_back({Candidate{.match = Match::suffix, .text = module + ".py"},
                     Candidate{.match = Match::suffix, .text = module + "/__init__.py"}});
  }
  return found;
}
}
