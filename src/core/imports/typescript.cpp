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

struct Alternative {
  std::size_t keep{};
  std::string tail{};
};

std::vector<Alternative> alternatives(std::string_view path, bool relative) {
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

void script_matches(Keys paths, std::string_view path, Matched& matched) {
  for (const Alternative& alternative : alternatives(path, true)) {
    const std::span<const PathKey> file =
        whole(narrowed(narrowed(paths, path.substr(0, alternative.keep)), alternative.tail));
    if (!file.empty()) {
      matched.take(file);
      return;
    }
  }
}

std::vector<Import> typescript_candidates(std::string_view importer, std::string_view specifier) {
  const bool relative = specifier == "." || specifier == ".." || specifier.starts_with("./") ||
                        specifier.starts_with("../");
  if (relative) {
    const std::optional<std::string> path = resolve(importer, specifier);
    return path ? std::vector<Import>{{Candidate{.match = Match::script, .text = *path}}}
                : std::vector<Import>{};
  }
  Import found;
  for (const Alternative& alternative : alternatives(specifier, false)) {
    found.push_back(Candidate{
        .match = Match::suffix,
        .text = std::string(specifier.substr(0, alternative.keep)).append(alternative.tail)});
  }
  return {found};
}
}
