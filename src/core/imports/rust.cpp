#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit::imports_detail {
namespace {
constexpr auto crate_roots =
    std::to_array<std::string_view>({"mod.rs", "lib.rs", "main.rs", "build.rs"});
constexpr auto root_folders =
    std::to_array<std::string_view>({"bin", "tests", "examples", "benches"});

struct Module {
  Keys keys{};
  std::span<const PathKey> best{};
  bool started{};
  bool crate{};
};

std::string module_folder(std::string_view importer) {
  std::string_view parent{};
  std::string_view base{};
  for (const auto part : std::views::split(importer, '/')) {
    parent = base;
    base = std::string_view(part.begin(), part.end());
  }
  const std::string folder(importer.substr(0, importer.size() - base.size()));
  if (std::ranges::contains(crate_roots, base) || std::ranges::contains(root_folders, parent)) {
    return folder;
  }
  return folder + std::string(base.substr(0, base.size() - 3)) + "/";
}

Module stepped(const Module& module, std::string_view word) {
  if (!module.started) {
    return Module{.keys = module.keys, .best = {}, .started = true, .crate = word == "crate"};
  }
  if (!module.crate || word == "self" || word == "*") {
    return module;
  }
  const Keys named = narrowed(module.keys, word);
  const Keys folder = narrowed(named, "/");
  const std::span<const PathKey> file = whole(narrowed(named, ".rs"));
  const std::span<const PathKey> sub = whole(narrowed(folder, "mod.rs"));
  return Module{.keys = folder,
                .best = !file.empty()  ? file
                        : !sub.empty() ? sub
                                       : module.best,
                .started = true,
                .crate = true};
}
}

std::vector<std::span<const PathKey>> module_matches(Keys tails, std::string_view tree) {
  const Module root{.keys = tails};
  std::vector<std::span<const PathKey>> found;
  std::vector<Module> lists;
  Module module = root;
  std::size_t start = 0;
  for (const std::size_t at : std::views::iota(std::size_t{}, tree.size() + 1)) {
    const char mark = at < tree.size() ? tree[at] : ',';
    if (mark != ':' && mark != '{' && mark != ',' && mark != '}') {
      continue;
    }
    const std::string_view word = tree.substr(start, at - start);
    start = at + 1;
    if (!word.empty()) {
      module = stepped(module, word);
    }
    if (mark == '{') {
      lists.push_back(module);
    } else if (mark != ':') {
      if (!word.empty()) {
        found.push_back(module.best);
      }
      module = lists.empty() ? root : lists.back();
      if (mark == '}' && !lists.empty()) {
        lists.pop_back();
      }
    }
  }
  return found;
}

std::vector<Import> rust_candidates(std::string_view importer, std::string_view text) {
  if (!text.starts_with("mod ")) {
    return {{Candidate{.match = Match::module, .text = std::string(text)}}};
  }
  const std::string module = module_folder(importer) + std::string(text.substr(4));
  return {{Candidate{.match = Match::path, .text = module + ".rs"},
           Candidate{.match = Match::path, .text = module + "/mod.rs"}}};
}
}
