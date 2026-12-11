#include <algorithm>
#include <array>
#include <ranges>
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
}

Import rust_candidates(std::string_view importer, std::string_view text) {
  if (text.starts_with("mod ")) {
    const std::string module = module_folder(importer) + std::string(text.substr(4));
    return {Candidate{.match = Match::path, .text = module + ".rs"},
            Candidate{.match = Match::path, .text = module + "/mod.rs"}};
  }
  std::vector<std::string> modules;
  std::string module;
  for (const auto part : std::views::split(text, std::string_view("::")) | std::views::drop(1)) {
    module += (module.empty() ? "" : "/") + std::string(part.begin(), part.end());
    modules.push_back(module);
  }
  Import found;
  for (const std::string& path : modules | std::views::reverse) {
    found.push_back(Candidate{.match = Match::suffix, .text = path + ".rs"});
    found.push_back(Candidate{.match = Match::suffix, .text = path + "/mod.rs"});
  }
  return found;
}
}
