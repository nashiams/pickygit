#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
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

Import candidates(Language language, std::string_view importer, std::string_view text) {
  Import found;
  switch (language) {
    case Language::typescript:
      found = imports_detail::typescript_candidates(importer, text);
      break;
    case Language::cpp:
      found = imports_detail::cpp_candidates(importer, text);
      break;
    case Language::rust:
      found = imports_detail::rust_candidates(importer, text);
      break;
    case Language::python:
      found = imports_detail::python_candidates(importer, text);
      break;
  }
  return found;
}

std::optional<std::string> imports_detail::resolve(std::string_view importer,
                                                   std::string_view relative) {
  const std::string path =
      std::string(importer.substr(0, importer.rfind('/') + 1)).append(relative);
  std::vector<std::string> parts;
  for (const auto segment : std::views::split(path, '/')) {
    const std::string_view name(segment.begin(), segment.end());
    if (name == "..") {
      if (parts.empty()) {
        return std::nullopt;
      }
      parts.pop_back();
    } else if (!name.empty() && name != ".") {
      parts.emplace_back(name);
    }
  }
  std::string resolved;
  for (const std::string& part : parts) {
    resolved += (resolved.empty() ? "" : "/") + part;
  }
  return resolved;
}
}
