#include <cstddef>
#include <cstdint>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit {
PathIndex index_paths(std::span<const std::string> paths) {
  PathIndex index;
  std::uint32_t at = 0;
  for (const std::string& path : paths) {
    if (!path.empty()) {
      index.emplace(Candidate{.suffix = false, .text = path}, at);
      index.emplace(Candidate{.suffix = true, .text = path}, at);
    }
    for (const std::size_t slash : std::views::iota(std::size_t{}, path.size())) {
      if (path[slash] == '/') {
        index.emplace(Candidate{.suffix = true, .text = path.substr(slash + 1)}, at);
      }
    }
    ++at;
  }
  return index;
}

std::vector<std::uint32_t> imported(const PathIndex& index, std::uint32_t importer,
                                    std::span<const Import> imports) {
  std::set<std::uint32_t> found;
  for (const Import& import : imports) {
    for (const Candidate& candidate : import) {
      const auto [first, last] = index.equal_range(candidate);
      for (const auto& match : std::ranges::subrange(first, last)) {
        if (match.second != importer) {
          found.insert(match.second);
        }
      }
      if (first != last) {
        break;
      }
    }
  }
  return {found.begin(), found.end()};
}
}
