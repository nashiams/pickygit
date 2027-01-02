#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "core/names/calls.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/opening.hpp"
#include "core/title/title.hpp"

namespace pickygit {
namespace {
constexpr auto known_types = std::to_array<std::string_view>(
    {"build", "chore", "ci", "docs", "feat", "fix", "perf", "refactor", "revert", "style", "test"});
constexpr auto code_types = std::to_array<std::string_view>({"feat", "fix", "perf", "refactor"});
constexpr std::size_t vague_in = 4;
constexpr std::size_t most_files = 100;
constexpr std::size_t longest_title = 72;

struct Shape {
  std::string type;
  std::string scope;
};

constexpr auto upper = [](char letter) { return letter >= 'A' && letter <= 'Z'; };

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
  Shape shape{.type = folded(head.substr(0, open)), .scope = {}};
  if (open < head.size()) {
    if (!head.ends_with(')') || open + 2 == head.size()) {
      return std::nullopt;
    }
    shape.scope = head.substr(open + 1, head.size() - open - 2);
  }
  return std::ranges::contains(known_types, shape.type) ? std::optional(shape) : std::nullopt;
}

std::string_view folder_name(std::string_view path) {
  std::string_view folder = path.substr(0, path.rfind('/') + 1);
  folder.remove_suffix(folder == "src/" || folder.ends_with("/src/") ? 4U : 0U);
  folder.remove_suffix(folder.empty() ? 0U : 1U);
  return folder.substr(folder.rfind('/') + 1);
}

std::string_view ending_of(std::string_view path) {
  return path.substr(std::max(path.rfind('/') + 1, path.rfind('.') + 1));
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
    return std::tuple(file.test, -static_cast<std::int64_t>(holding.added + holding.removed),
                      std::string_view(file.diff.new_path));
  });
}

template <typename Map>
const typename Map::mapped_type& learned(const Map& map, const std::string& key) {
  static const typename Map::mapped_type none{};
  const auto found = map.find(key);
  return found == map.end() ? none : found->second;
}

std::string scope_of(const Style& style, const std::string& path) {
  const std::string& own = learned(style.scopes, path);
  return own.empty() ? learned(style.scopes, plan_detail::folder_of(path)) : own;
}

std::string type_of(const Style& style, const std::string& ending) {
  std::pair<std::uint32_t, std::string> commonest{0, "feat"};
  for (const auto& [type, times] : learned(style.types, ending)) {
    commonest = std::max(commonest, {times, type});
  }
  return commonest.second;
}

Title title_of(std::span<const ChangedFile> files, std::span<const Holding> held,
               const Style& style) {
  const Holding main = main_of(files, held);
  const ChangedFile& file = files[main.file];
  const std::string& path = file.diff.new_path;
  Title title{.verb = verb_of(file.diff, main),
              .name = std::string(names_detail::stem_of(path)),
              .file = main.file};
  const std::string_view folder = folder_name(path);
  const bool vague = learned(style.folders, title.name).size() >= vague_in;
  if (!folder.empty() && (file.binary || vague)) {
    title.name = folder;
  }
  if (style.conventional) {
    const std::string usual = type_of(style, std::string(ending_of(path)));
    const bool made = title.verb == "add" && std::ranges::contains(code_types, usual);
    const std::string type = file.test ? "test" : made ? "feat" : usual;
    const std::string scope =
        type == "chore" || !style.scoped ? "" : scope_of(style, file.diff.old_path);
    title.type = type + (scope.empty() ? "" : "(" + scope + ")") + ": ";
  }
  return title;
}
}

Style style_of(const History& history) {
  Style style{};
  std::size_t shaped = 0;
  std::size_t scoped = 0;
  std::size_t capital = 0;
  for (const Logged& commit : history.commits) {
    const std::string_view subject = without_number(commit.subject);
    capital += std::ranges::any_of(subject | std::views::take(1), upper) ? 1U : 0U;
    const Shape shape = shape_of(subject).value_or(Shape{});
    shaped += shape.type.empty() ? 0U : 1U;
    scoped += shape.scope.empty() ? 0U : 1U;
    const std::span<const std::string> files(commit.files);
    std::set<std::string_view> endings;
    for (const std::string& file : files.size() > most_files ? files.first(0) : files) {
      style.folders[std::string(names_detail::stem_of(file))].insert(plan_detail::folder_of(file));
      if (!shape.type.empty()) {
        endings.insert(ending_of(file));
      }
      if (!shape.scope.empty()) {
        style.scopes.try_emplace(file, shape.scope);
        style.scopes.try_emplace(plan_detail::folder_of(file), shape.scope);
      }
    }
    for (const std::string_view ending : endings) {
      ++style.types[std::string(ending)][shape.type];
    }
  }
  const std::size_t total = history.commits.size();
  style.conventional =
      history.commitlint || shape_of(history.template_line).has_value() || 2 * shaped > total;
  style.scoped = 2 * scoped > shaped;
  style.capital = 2 * capital > total;
  return style;
}

std::vector<std::string> drafts(std::span<const ChangedFile> files, std::span<const Slot> slots,
                                const Plan& planned, const Style& style) {
  std::vector<Title> titles;
  for (const std::vector<Holding>& held : holdings(files, slots, planned)) {
    titles.push_back(title_of(files, held, style));
  }
  const std::vector<std::string> opened = openings(files, slots, planned, titles);
  std::vector<std::string> texts;
  for (const std::uint32_t at : plan_detail::indexes(titles.size())) {
    const Title& title = titles[at];
    std::string text = opened[at] + title.name;
    if (opened[at].empty() || title.type.size() + text.size() > longest_title) {
      text = title.verb + " " + title.name;
    }
    if (style.capital && !style.conventional) {
      text.front() = static_cast<char>(text.front() - 'a' + 'A');
    }
    texts.push_back(title.type + text);
    std::ranges::replace_if(
        texts.back(), [](unsigned char letter) { return letter < 0x20 || letter == 0x7F; }, '?');
  }
  return texts;
}
}
