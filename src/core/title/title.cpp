#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"

namespace pickygit {
namespace {
constexpr auto known_types = std::to_array<std::string_view>(
    {"build", "chore", "ci", "docs", "feat", "fix", "perf", "refactor", "revert", "style", "test"});
constexpr auto code_types = std::to_array<std::string_view>({"feat", "fix", "perf", "refactor"});
constexpr auto vague_names =
    std::to_array<std::string_view>({"index", "mod", "lib", "main", "__init__"});
constexpr auto doc_extensions = std::to_array<std::string_view>({"md", "rst", "adoc"});
constexpr std::size_t most_files = 100;

struct Shape {
  std::string type;
  std::string scope;
};

bool upper(char letter) { return letter >= 'A' && letter <= 'Z'; }

std::string_view without_number(std::string_view subject) {
  const std::size_t open = std::min(subject.rfind(" (#"), subject.size());
  const std::string_view digits = subject.substr(std::min(open + 3, subject.size()));
  const bool number =
      digits.ends_with(')') && to_number(digits.substr(0, digits.size() - 1)).has_value();
  return subject.substr(0, number ? open : subject.size());
}

std::optional<Shape> shape_of(std::string_view subject) {
  const std::size_t colon = subject.find(": ");
  if (colon == std::string_view::npos || colon + 2 == subject.size()) {
    return std::nullopt;
  }
  std::string_view head = subject.substr(0, colon);
  head.remove_suffix(head.ends_with('!') ? 1U : 0U);
  const std::size_t open = std::min(head.find('('), head.size());
  Shape shape{.type = std::string(head.substr(0, open)), .scope = {}};
  if (open < head.size()) {
    if (!head.ends_with(')') || open + 2 == head.size()) {
      return std::nullopt;
    }
    shape.scope = head.substr(open + 1, head.size() - open - 2);
  }
  std::ranges::transform(shape.type, shape.type.begin(), [](char letter) {
    return upper(letter) ? static_cast<char>(letter - 'A' + 'a') : letter;
  });
  return std::ranges::contains(known_types, shape.type) ? std::optional(shape) : std::nullopt;
}

std::string_view folder_name(std::string_view path) {
  std::string_view folder = path.substr(0, path.rfind('/') + 1);
  if (folder == "src/" || folder.ends_with("/src/")) {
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
  const std::string_view file = path.substr(path.rfind('/') + 1);
  const std::string_view extension = file.substr(std::min(stem_of(file).size() + 1, file.size()));
  return std::ranges::contains(doc_extensions, extension) ||
         ('/' + std::string(path)).contains("/docs/");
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

Holding main_of(std::span<const ChangedFile> files, std::span<const Holding> held) {
  return std::ranges::min(held, {}, [&files](const Holding& holding) {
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
  const Holding main = main_of(files, held);
  const FileDiff& diff = files[main.file].diff;
  const std::string verb = verb_of(diff, main);
  std::string_view name = stem_of(diff.new_path);
  const std::string_view folder = folder_name(diff.new_path);
  if (!folder.empty() && (std::ranges::contains(vague_names, name) ||
                          all([](const ChangedFile&, bool asset) { return asset; }))) {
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
  const std::string scope = type == "chore" || !style.scoped ? "" : scope_of(files, held, style);
  return std::string(type) + (scope.empty() ? "" : "(" + scope + ")") + ": " + text;
}
}

Style style_of(const History& history) {
  Style style{};
  std::size_t shaped = 0;
  std::size_t scoped = 0;
  std::size_t capital = 0;
  for (const std::uint32_t at : plan_detail::indexes(history.commits.size())) {
    const std::string_view subject = without_number(history.commits[at].subject);
    capital += std::ranges::any_of(subject | std::views::take(1), upper) ? 1U : 0U;
    const std::optional<Shape> shape = shape_of(subject);
    if (!shape) {
      continue;
    }
    ++shaped;
    scoped += shape->scope.empty() ? 0U : 1U;
    const std::span<const std::string> files(history.commits[at].files);
    for (const std::string& file : files.size() > most_files ? files.first(0) : files) {
      if (std::ranges::contains(code_types, shape->type)) {
        style.types.try_emplace(file, shape->type);
      }
      if (!shape->scope.empty()) {
        style.scopes.try_emplace(file, at, shape->scope);
        style.scopes.try_emplace(plan_detail::folder_of(file), at, shape->scope);
      }
    }
  }
  const std::size_t total = history.commits.size();
  style.conventional =
      history.commitlint || shape_of(history.template_line).has_value() || 2 * shaped > total;
  style.scoped = 2 * scoped > shaped;
  style.capital = 2 * capital > total;
  return style;
}

std::vector<std::string> drafts(std::span<const ChangedFile> files,
                                std::span<const std::vector<Holding>> held, const Style& style) {
  const std::vector<std::optional<std::uint32_t>> assets = plan_detail::assets_of(files);
  std::vector<std::string> titles;
  for (const std::vector<Holding>& each : held) {
    std::string title = drafted(files, each, assets, style);
    std::ranges::replace_if(
        title,
        [](char letter) { return static_cast<unsigned char>(letter) < 0x20 || letter == 0x7F; },
        '?');
    titles.push_back(std::move(title));
  }
  return titles;
}
}
