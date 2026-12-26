#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

#include "core/plan/plan.hpp"
#include "core/title/history.hpp"
#include "core/title/style.hpp"

namespace pickygit {
namespace {
constexpr auto known_types = std::to_array<std::string_view>(
    {"build", "chore", "ci", "docs", "feat", "fix", "perf", "refactor", "revert", "style", "test"});
constexpr auto code_types = std::to_array<std::string_view>({"feat", "fix", "perf", "refactor"});
constexpr std::size_t most_files = 100;

struct Shape {
  std::string type;
  std::string scope;
};

bool listed(std::span<const std::string_view> names, std::string_view name) {
  return std::ranges::find(names, name) != names.end();
}

bool upper(char letter) { return letter >= 'A' && letter <= 'Z'; }

std::string_view without_number(std::string_view subject) {
  const std::size_t open = std::min(subject.rfind(" (#"), subject.size());
  const std::string_view digits = subject.substr(std::min(open + 3, subject.size()));
  const bool number = digits.size() > 1 && digits.ends_with(')') &&
                      std::ranges::all_of(digits.substr(0, digits.size() - 1), [](char letter) {
                        return letter >= '0' && letter <= '9';
                      });
  return subject.substr(0, number ? open : subject.size());
}

std::optional<Shape> shape_of(std::string_view subject) {
  const std::size_t colon = subject.find(": ");
  if (colon == std::string_view::npos || colon + 2 == subject.size()) {
    return std::nullopt;
  }
  const std::string_view head = subject.substr(0, colon);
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
  return listed(known_types, shape.type) ? std::optional(shape) : std::nullopt;
}

void learn(Style& style, const Shape& shape, std::span<const std::string> files, std::uint32_t at) {
  for (const std::string& file : files.size() > most_files ? files.first(0) : files) {
    if (listed(code_types, shape.type)) {
      style.types.try_emplace(file, shape.type);
    }
    if (!shape.scope.empty()) {
      style.scopes.try_emplace(file, at, shape.scope);
      style.scopes.try_emplace(plan_detail::folder_of(file), at, shape.scope);
    }
  }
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
    if (shape) {
      ++shaped;
      scoped += shape->scope.empty() ? 0U : 1U;
      learn(style, *shape, history.commits[at].files, at);
    }
  }
  const std::size_t total = history.commits.size();
  style.conventional =
      history.commitlint || shape_of(history.template_line).has_value() || 2 * shaped > total;
  style.scoped = 2 * scoped > shaped;
  style.capital = 2 * capital > total;
  return style;
}
}
