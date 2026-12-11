#include <algorithm>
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
std::vector<std::string_view> tails(std::string_view path) {
  std::vector<std::string_view> found;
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

std::string_view text_of(std::span<const std::string> names, const PathKey& key) {
  return std::string_view(names[key.path]).substr(key.from, key.size);
}

std::vector<std::span<const PathKey>> matches_of(const PathIndex& index,
                                                 const Candidate& candidate) {
  std::vector<std::span<const PathKey>> found;
  switch (candidate.match) {
    case Match::path:
      found.push_back(imports_detail::whole(imports_detail::narrowed(
          {.names = index.names, .keys = index.paths, .depth = 0}, candidate.text)));
      break;
    case Match::suffix:
      found.push_back(imports_detail::whole(imports_detail::narrowed(
          {.names = index.names, .keys = index.tails, .depth = 0}, candidate.text)));
      break;
    case Match::module:
      found = imports_detail::module_matches(
          {.names = index.names, .keys = index.tails, .depth = 0}, candidate.text);
      break;
    case Match::package: {
      const std::string folder = candidate.text + "/";
      for (const std::string_view tail : tails(folder)) {
        found.push_back(imports_detail::whole(imports_detail::narrowed(
            {.names = index.names, .keys = index.folders, .depth = 0}, tail)));
      }
      break;
    }
  }
  return found;
}
}

imports_detail::Keys imports_detail::narrowed(Keys within, std::string_view piece) {
  const auto [first, last] =
      std::ranges::equal_range(within.keys, piece, {}, [within, piece](const PathKey& key) {
        return text_of(within.names, key).substr(within.depth, piece.size());
      });
  return Keys{
      .names = within.names, .keys = std::span(first, last), .depth = within.depth + piece.size()};
}

std::span<const PathKey> imports_detail::whole(Keys within) {
  const auto [first, last] = std::ranges::equal_range(within.keys, within.depth, {},
                                                      [](const PathKey& key) { return key.size; });
  return {first, last};
}

PathIndex index_paths(std::span<const std::string> paths) {
  PathIndex index{.names = {paths.begin(), paths.end()}};
  std::uint32_t at = 0;
  for (const std::string& path : paths) {
    if (!path.empty()) {
      index.paths.push_back(PathKey{.path = at, .from = 0, .size = path.size()});
    }
    for (const std::string_view tail : tails(path)) {
      index.tails.push_back(
          PathKey{.path = at, .from = path.size() - tail.size(), .size = tail.size()});
    }
    if (path.ends_with(".go") && path.contains('/')) {
      index.folders.push_back(PathKey{.path = at, .from = 0, .size = path.rfind('/') + 1});
    }
    ++at;
  }
  const auto text = [&index](const PathKey& key) { return text_of(index.names, key); };
  std::ranges::sort(index.paths, {}, text);
  std::ranges::sort(index.tails, {}, text);
  std::ranges::sort(index.folders, {}, text);
  return index;
}

std::vector<std::uint32_t> imported(const PathIndex& index, std::uint32_t importer,
                                    std::span<const Import> imports) {
  std::set<std::uint32_t> found;
  for (const Import& import : imports) {
    for (const Candidate& candidate : import) {
      std::vector<std::uint32_t> matches;
      for (const std::span<const PathKey> keys : matches_of(index, candidate)) {
        for (const PathKey& key : keys) {
          matches.push_back(key.path);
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

std::vector<Import> candidates(Language language, std::string_view importer,
                               std::string_view text) {
  std::vector<Import> found;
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
