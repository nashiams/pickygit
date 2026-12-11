#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
std::vector<Import> cpp_candidates(std::string_view importer, std::string_view include) {
  if (include.size() < 2) {
    return {};
  }
  const std::string written(include.substr(1, include.size() - 2));
  Import found;
  if (include.starts_with('"')) {
    const std::optional<std::string> path = resolve(importer, written);
    if (path) {
      found.push_back(Candidate{.match = Match::path, .text = *path});
    }
  }
  found.push_back(Candidate{.match = Match::suffix, .text = written});
  return {found};
}
}
