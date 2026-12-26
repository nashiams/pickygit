#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
namespace {
struct Swap {
  std::string_view javascript;
  std::string_view typescript;
};

constexpr auto swaps = std::to_array<Swap>({{.javascript = ".js", .typescript = ".ts"},
                                            {.javascript = ".js", .typescript = ".tsx"},
                                            {.javascript = ".jsx", .typescript = ".tsx"},
                                            {.javascript = ".mjs", .typescript = ".mts"},
                                            {.javascript = ".cjs", .typescript = ".cts"}});

struct Alternative {
  std::size_t keep{};
  std::string tail{};
};

std::vector<Alternative> alternatives(std::string_view path, bool relative,
                                      std::span<const std::string_view> extensions) {
  std::vector<Alternative> found{{.keep = path.size()}};
  for (const Swap& swap : swaps) {
    if (path.ends_with(swap.javascript)) {
      found.push_back(
          {.keep = path.size() - swap.javascript.size(), .tail = std::string(swap.typescript)});
    }
  }
  for (const std::string_view extension : extensions) {
    found.push_back({.keep = path.size(), .tail = std::string(extension)});
  }
  const std::string_view index = relative && path.empty() ? "index" : "/index";
  for (const std::string_view extension : extensions) {
    found.push_back({.keep = path.size(), .tail = std::string(index).append(extension)});
  }
  return found;
}
}

std::vector<Import> typescript_candidates(std::string_view importer, std::string_view specifier,
                                          std::span<const std::string_view> extensions) {
  const bool relative = specifier == "." || specifier == ".." || specifier.starts_with("./") ||
                        specifier.starts_with("../");
  const std::optional<std::string> path =
      relative ? resolve(importer, specifier) : std::string(specifier);
  if (!path) {
    return {};
  }
  Import found;
  for (const Alternative& alternative : alternatives(*path, relative, extensions)) {
    found.push_back(Candidate{.match = relative ? Match::path : Match::suffix,
                              .text = path->substr(0, alternative.keep).append(alternative.tail)});
  }
  return {found};
}
}
