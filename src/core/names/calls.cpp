#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "core/group/group.hpp"
#include "core/names/calls.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::names_detail {
namespace {
constexpr std::ptrdiff_t deepest = 32;
constexpr std::size_t crowd = 32;
constexpr std::size_t most_alike = 256;

struct Reader {
  const Calls& calls;
  std::string_view stem;
  std::string_view folder;
  Paths home{};
  Heard heard{};
};

std::string_view base_in(std::string_view path) { return path.substr(path.rfind('/') + 1); }

std::string_view without_ending(std::string_view path) {
  return path.substr(0, path.size() - base_in(path).size() + stem_of(path).size());
}

Paths parts_of(std::string_view folder) {
  Paths parts;
  for (const auto part : folder | std::views::split('/')) {
    parts.emplace(part.begin(), part.end());
  }
  return parts;
}

void keep_under(Index& index, std::size_t most) {
  std::erase_if(index, [most](const auto& entry) { return entry.second.size() > most; });
}

bool in_path(char letter) {
  return letter == '_' || (letter >= '-' && letter <= '9') || (letter >= 'a' && letter <= 'z') ||
         (letter >= 'A' && letter <= 'Z');
}

std::string slashed(std::string_view text) {
  std::string path;
  for (const char letter : text) {
    if (letter == ':' && path.ends_with(':')) {
      path.back() = path.size() > 1 && in_path(path[path.size() - 2]) ? '/' : ' ';
    } else {
      path += letter == '\\' ? '/' : letter;
    }
  }
  return path;
}

std::unordered_set<std::string_view> tokens_in(std::string_view text) {
  std::unordered_set<std::string_view> tokens;
  for (const std::string_view run : runs_of(text, [](char letter) { return in_path(letter); })) {
    const std::string_view token = run.substr(0, run.find_last_not_of("-./") + 1);
    if (std::ranges::any_of(token, [](char letter) { return letter >= '-' && letter <= '/'; })) {
      tokens.insert(token);
    }
  }
  return tokens;
}

std::string from_folder(std::string_view folder, std::string_view way) {
  std::string path(folder);
  for (const auto step : way | std::views::split('/')) {
    const std::string_view part(step.begin(), step.end());
    if (part == ".." && path.empty()) {
      return {};
    }
    if (part == "..") {
      path.resize(folder_in(path).size());
    } else if (!part.empty() && part != ".") {
      path += path.empty() ? "" : "/";
      path += part;
    }
  }
  return path;
}

void hear(Reader& reader, const Index& index, std::string_view key, Clarity how) {
  const auto found = index.find(key);
  if (found != index.end()) {
    for (const std::uint32_t file : found->second) {
      reader.heard[file] = std::max(reader.heard[file], how);
    }
  }
}

void hear_name(Reader& reader, std::string_view name) {
  if (name != reader.stem && !reader.home.contains(name)) {
    hear(reader, reader.calls.names, name, Clarity::word);
  }
}

void hear_end(Reader& reader, std::string_view end) {
  hear(reader, reader.calls.tails, end, Clarity::path);
  hear_name(reader, end);
}

void follow(Reader& reader, std::string_view way) {
  const std::string path = from_folder(reader.folder, way);
  const std::string_view tail = way.substr(std::min(way.find_first_not_of("./"), way.size()));
  hear(reader, reader.calls.paths, path, Clarity::path);
  hear(reader, reader.calls.paths, without_ending(path), Clarity::path);
  hear_end(reader, tail);
  hear_end(reader, without_ending(tail));
}

void follow_dots(Reader& reader, std::string_view token) {
  const std::size_t dots = token.find_first_not_of('.');
  const std::string_view name = token.substr(dots);
  std::string folders(name);
  std::ranges::replace(folders, '.', '/');
  std::string up;
  for (std::size_t dot = 1; dot < dots; ++dot) {
    up += "../";
  }
  follow(reader, up + folders);
  if (dots == 0) {
    follow(reader, name);
  } else {
    hear_end(reader, name);
  }
}
}

std::string_view folder_in(std::string_view path) {
  return path.substr(0, path.size() - std::min(base_in(path).size() + 1, path.size()));
}

std::string_view stem_of(std::string_view path) {
  const std::string_view base = base_in(path);
  const std::size_t dot = base.rfind('.');
  return base.substr(0, dot == 0 ? base.size() : dot);
}

void put(Index& index, std::string_view key, std::uint32_t at) {
  std::vector<std::uint32_t>& files = index[key];
  if (files.empty() || files.back() != at) {
    files.push_back(at);
  }
}

void thin(Index& index) { keep_under(index, most_alike); }

Calls calls_of(const Names& paths, const Paths& shared) {
  Calls calls{.names_of = std::vector<std::vector<Name>>(paths.size())};
  for (const std::uint32_t at : plan_detail::indexes(paths.size())) {
    const std::string_view path = paths[at];
    if (path.empty()) {
      continue;
    }
    const std::string_view folder = folder_in(path);
    Names ways{path, without_ending(path)};
    calls.names_of[at].push_back(Name{.folder = folder, .text = stem_of(path)});
    if (!folder.empty() && shared.contains(stem_of(path))) {
      ways.push_back(folder);
      calls.names_of[at].push_back(Name{.folder = folder_in(folder), .text = base_in(folder)});
    }
    const bool shallow = std::ranges::count(path, '/') <= deepest;
    for (std::string_view way : ways) {
      put(calls.paths, way, at);
      for (; shallow && way.contains('/'); way.remove_prefix(way.find('/') + 1)) {
        put(calls.tails, way, at);
      }
    }
    if (base_in(path) != stem_of(path)) {
      put(calls.tails, base_in(path), at);
    }
    for (const Name& name : calls.names_of[at]) {
      put(calls.names, name.text, at);
    }
    for (const std::string_view part : parts_of(shallow ? folder : std::string_view{})) {
      put(calls.folders, part, at);
    }
  }
  thin(calls.paths);
  thin(calls.tails);
  keep_under(calls.names, crowd);
  keep_under(calls.folders, crowd);
  return calls;
}

Heard named_in(std::string_view text, const Names& words, std::string_view by, const Calls& calls) {
  Reader reader{.calls = calls,
                .stem = stem_of(by),
                .folder = folder_in(by),
                .home = parts_of(folder_in(by))};
  Names known;
  std::ranges::copy_if(words, std::back_inserter(known), [&calls](std::string_view word) {
    return calls.names.contains(word) || calls.folders.contains(word);
  });
  sort_once(known);
  for (const std::string_view word : known) {
    hear_name(reader, word);
    if (!reader.home.contains(word)) {
      hear(reader, calls.folders, word, Clarity::folder);
    }
  }
  const std::string slashes = slashed(text);
  for (const std::string_view token : tokens_in(slashes)) {
    if (token.contains('/')) {
      follow(reader, token);
    } else {
      follow_dots(reader, token);
    }
  }
  return reader.heard;
}
}
