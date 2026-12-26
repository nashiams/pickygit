#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/style.hpp"
#include "core/title/title.hpp"

namespace pickygit {
namespace {
constexpr auto vague_names =
    std::to_array<std::string_view>({"index", "mod", "lib", "main", "__init__"});
constexpr auto doc_extensions = std::to_array<std::string_view>({"md", "rst", "adoc"});

bool listed(std::span<const std::string_view> names, std::string_view name) {
  return std::ranges::find(names, name) != names.end();
}

std::string_view folder_name(std::string_view path) {
  std::string_view folder = path.substr(0, path.rfind('/') + 1);
  if (folder.ends_with("/src/")) {
    folder.remove_suffix(4);
  }
  folder.remove_suffix(folder.empty() ? 0U : 1U);
  return folder.substr(folder.rfind('/') + 1);
}

std::string_view stem_of(std::string_view path) {
  const std::string_view file = path.substr(path.rfind('/') + 1);
  return file.substr(0, file.rfind('.') == 0 ? file.size() : file.rfind('.'));
}

bool is_doc(std::string_view path) {
  const std::string_view stem = stem_of(path);
  const std::string_view file = path.substr(path.rfind('/') + 1);
  return (stem.size() < file.size() && listed(doc_extensions, file.substr(stem.size() + 1))) ||
         path.starts_with("docs/") || path.contains("/docs/");
}

std::string verb_of(const FileDiff& diff, const Holding& holding) {
  if (holding.creates && plan_detail::added(diff)) {
    return "add";
  }
  if (holding.ends && plan_detail::deleted(diff)) {
    return "remove";
  }
  return holding.creates && diff.old_path != diff.new_path ? "rename" : "update";
}

const Holding& main_of(std::span<const ChangedFile> files, std::span<const Holding> held) {
  return *std::ranges::min_element(held, {}, [&files](const Holding& holding) {
    const ChangedFile& file = files[holding.file];
    return std::tuple(!file.code || plan_detail::is_test(file),
                      -static_cast<std::int64_t>(holding.added + holding.removed),
                      std::string_view(file.diff.new_path));
  });
}

std::string scope_of(std::span<const ChangedFile> files, std::span<const Holding> held,
                     const Style& style) {
  for (const bool folder : {false, true}) {
    std::pair<std::uint32_t, std::string> newest{std::numeric_limits<std::uint32_t>::max(), ""};
    for (const Holding& holding : held) {
      const std::string& path = files[holding.file].diff.old_path;
      const auto found = style.scopes.find(folder ? plan_detail::folder_of(path) : path);
      newest = found == style.scopes.end() ? newest : std::min(newest, found->second);
    }
    if (!newest.second.empty()) {
      return newest.second;
    }
  }
  return {};
}

std::string drafted(std::span<const ChangedFile> files, std::span<const Holding> held,
                    std::span<const std::optional<std::uint32_t>> assets, const Style& style) {
  const auto all = [&](const auto& wanted) {
    return std::ranges::all_of(held, [&](const Holding& holding) {
      return wanted(files[holding.file], assets[holding.file].has_value());
    });
  };
  const Holding& main = main_of(files, held);
  const FileDiff& diff = files[main.file].diff;
  const std::string verb = verb_of(diff, main);
  std::string_view name = stem_of(diff.new_path);
  const std::string_view folder = folder_name(diff.new_path);
  if (!folder.empty() &&
      (listed(vague_names, name) || all([](const ChangedFile&, bool asset) { return asset; }))) {
    name = folder;
  }
  std::string text = verb + " " + std::string(name);
  if (!style.conventional) {
    text.front() = style.capital ? static_cast<char>(text.front() - 'a' + 'A') : text.front();
    return text;
  }
  const bool config = all([](const ChangedFile& file, bool asset) {
    return plan_detail::place_of(file) == plan_detail::Place::first && !asset;
  });
  const auto learned = style.types.find(diff.old_path);
  const std::string_view type =
      all([](const ChangedFile& file, bool) { return plan_detail::is_test(file); })   ? "test"
      : all([](const ChangedFile& file, bool) { return is_doc(file.diff.new_path); }) ? "docs"
      : config                                                                        ? "chore"
      : verb == "add" || learned == style.types.end()                                 ? "feat"
                                                      : std::string_view(learned->second);
  const std::string scope = config || !style.scoped ? "" : scope_of(files, held, style);
  return std::string(type) + (scope.empty() ? "" : "(" + scope + ")") + ": " + text;
}
}

std::vector<std::string> drafts(std::span<const ChangedFile> files, const Plan& planned,
                                const Style& style) {
  const std::vector<std::optional<std::uint32_t>> assets = plan_detail::assets_of(files);
  std::vector<std::string> titles;
  for (const std::vector<Holding>& held : holdings(files, planned)) {
    std::string title = drafted(files, held, assets, style);
    std::ranges::replace_if(
        title,
        [](char letter) { return static_cast<unsigned char>(letter) < 0x20 || letter == 0x7F; },
        '?');
    titles.push_back(std::move(title));
  }
  return titles;
}
}
