#include <string>
#include <string_view>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
Import go_candidates(std::string_view path) {
  return {Candidate{.match = Match::package, .text = std::string(path)}};
}
}
