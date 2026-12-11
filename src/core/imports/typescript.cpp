#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
namespace {
constexpr auto extensions =
    std::to_array<std::string_view>({".ts", ".tsx", ".mts", ".cts", ".js", ".jsx", ".mjs", ".cjs"});

struct Swap {
  std::string_view javascript;
  std::string_view typescript;
};

constexpr auto swaps = std::to_array<Swap>({{.javascript = ".js", .typescript = ".ts"},
                                            {.javascript = ".js", .typescript = ".tsx"},
                                            {.javascript = ".jsx", .typescript = ".tsx"},
                                            {.javascript = ".mjs", .typescript = ".mts"},
                                            {.javascript = ".cjs", .typescript = ".cts"}});
}

std::vector<Import> typescript_candidates(std::string_view importer, std::string_view specifier) {
  const bool relative = specifier == "." || specifier == ".." || specifier.starts_with("./") ||
                        specifier.starts_with("../");
  const std::optional<std::string> path =
      relative ? resolve(importer, specifier) : std::string(specifier);
  if (!path) {
    return {};
  }
  const std::string index = *path + (relative && path->empty() ? "index" : "/index");
  const Match match = relative ? Match::path : Match::suffix;
  Import found{Candidate{.match = match, .text = *path}};
  for (const Swap& swap : swaps) {
    if (path->ends_with(swap.javascript)) {
      found.push_back(Candidate{
          .match = match,
          .text = path->substr(0, path->size() - swap.javascript.size()).append(swap.typescript)});
    }
  }
  for (const std::string_view extension : extensions) {
    found.push_back(Candidate{.match = match, .text = std::string(*path).append(extension)});
  }
  for (const std::string_view extension : extensions) {
    found.push_back(Candidate{.match = match, .text = std::string(index).append(extension)});
  }
  return {found};
}
}
