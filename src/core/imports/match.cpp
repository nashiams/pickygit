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
namespace {
std::vector<std::string> tails(const std::string& path) {
  std::vector<std::string> found;
  if (!path.empty()) {
    found.push_back(path);
  }
  for (const std::size_t slash : std::views::iota(std::size_t{}, path.size())) {
    if (path[slash] == '/') {
      found.push_back(path.substr(slash + 1));
    }
  }
  return found;
}

std::vector<Candidate> keys_of(const Candidate& candidate) {
  if (candidate.match != Match::package) {
    return {candidate};
  }
  std::vector<Candidate> keys;
  for (const std::string& tail : tails(candidate.text + "/")) {
    keys.push_back(Candidate{.match = Match::package, .text = tail});
  }
  return keys;
}
}

PathIndex index_paths(std::span<const std::string> paths) {
  PathIndex index;
  std::uint32_t at = 0;
  for (const std::string& path : paths) {
    if (!path.empty()) {
      index.emplace(Candidate{.match = Match::path, .text = path}, at);
    }
    for (const std::string& tail : tails(path)) {
      index.emplace(Candidate{.match = Match::suffix, .text = tail}, at);
    }
    const std::string folder = path.substr(0, path.rfind('/') + 1);
    if (path.ends_with(".go") && !folder.empty()) {
      index.emplace(Candidate{.match = Match::package, .text = folder}, at);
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
      std::vector<std::uint32_t> matches;
      for (const Candidate& key : keys_of(candidate)) {
        const auto [first, last] = index.equal_range(key);
        for (const auto& match : std::ranges::subrange(first, last)) {
          matches.push_back(match.second);
        }
      }
      for (const std::uint32_t at : matches) {
        if (at != importer) {
          found.insert(at);
        }
      }
      if (!matches.empty()) {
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
    case Language::go:
      found = imports_detail::go_candidates(text);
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
