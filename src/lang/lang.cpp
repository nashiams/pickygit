#include <algorithm>
#include <array>
#include <string_view>

#include "lang/lang.hpp"

namespace pickygit {
bool is_code(std::string_view path) {
  constexpr auto endings = std::to_array<std::string_view>(
      {".ts", ".tsx", ".mts", ".cts", ".js", ".jsx", ".mjs", ".cjs", ".cpp", ".hpp", ".h", ".cc",
       ".cxx", ".ipp", ".rs", ".py", ".go"});
  return std::ranges::contains(endings, path.substr(std::min(path.rfind('.'), path.size())));
}
}
