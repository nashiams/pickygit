#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/imports/imports.hpp"
#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
struct Named {
  std::string_view name{};
  Role role{};
};

constexpr auto role_names = std::to_array<Named>({{"string", Role::string},
                                                  {"text", Role::text},
                                                  {"name", Role::name},
                                                  {"_", Role::test},
                                                  {"reparse", Role::reparse},
                                                  {"drop", Role::drop},
                                                  {"list", Role::list},
                                                  {"skip", Role::skip},
                                                  {"attached", Role::attached},
                                                  {"to", Role::to}});

enum class Predicate { equal, unequal, prefix };

using Word = std::optional<std::string_view>;

constexpr Word capture = std::nullopt;
constexpr Word any = std::string_view();

struct Form {
  std::array<Word, 3> words{};
  Predicate predicate{};
};

constexpr auto forms =
    std::to_array<Form>({{.words = {"eq?", capture, any}, .predicate = Predicate::equal},
                         {.words = {"not-eq?", capture, any}, .predicate = Predicate::unequal},
                         {.words = {"set!", "prefix", any}, .predicate = Predicate::prefix}});

Word word_of(const TSQuery& query, TSQueryPredicateStep step) {
  if (step.type == TSQueryPredicateStepTypeCapture) {
    return capture;
  }
  std::uint32_t length{};
  const std::string_view text{ts_query_string_value_for_id(&query, step.value_id, &length), length};
  return text;
}

Pattern pattern_of(const TSQuery& query, std::uint32_t index) {
  std::uint32_t count{};
  const std::span<const TSQueryPredicateStep> steps{
      ts_query_predicates_for_pattern(&query, index, &count), count};
  Pattern pattern;
  std::vector<Word> words;
  for (const std::size_t at : std::views::iota(std::size_t{}, steps.size())) {
    if (steps[at].type != TSQueryPredicateStepTypeDone) {
      const Word word = word_of(query, steps[at]);
      words.push_back(words.size() == 2 ? word.transform([](std::string_view) { return *any; })
                                        : word);
      continue;
    }
    const auto form = std::ranges::find_if(
        forms, [&words](const Form& known) { return std::ranges::equal(known.words, words); });
    PICKYGIT_ASSERT(form != forms.end());
    const std::string text(*word_of(query, steps[at - 1]));
    switch (form->predicate) {
      case Predicate::prefix:
        pattern.prefix = text;
        break;
      case Predicate::equal:
      case Predicate::unequal:
        pattern.tests.push_back(Test{.capture = steps[at - 2].value_id,
                                     .text = text,
                                     .equal = form->predicate == Predicate::equal});
        break;
    }
    words.clear();
  }
  return pattern;
}
}

Reader compiled(Language language, std::vector<std::string_view> extensions,
                const TSLanguage& grammar, std::string_view source, bool defused,
                std::string_view raw) {
  std::uint32_t offset{};
  TSQueryError error{};
  Reader reader{
      .language = language,
      .extensions = std::move(extensions),
      .grammar = grammar,
      .defused = defused,
      .raw = raw,
      .query = std::unique_ptr<TSQuery, QueryFree>(ts_query_new(
          &grammar, source.data(), static_cast<std::uint32_t>(source.size()), &offset, &error)),
      .roles = {},
      .patterns = {}};
  PICKYGIT_ASSERT(reader.query);
  for (const std::uint32_t id :
       std::views::iota(std::uint32_t{}, ts_query_capture_count(reader.query.get()))) {
    std::uint32_t length{};
    const std::string_view name{ts_query_capture_name_for_id(reader.query.get(), id, &length),
                                length};
    const auto known = static_cast<std::size_t>(
        std::ranges::find(role_names, name.starts_with('_') ? "_" : name, &Named::name) -
        role_names.begin());
    PICKYGIT_ASSERT(known != role_names.size());
    reader.roles.push_back(role_names[known].role);
  }
  for (const std::uint32_t index :
       std::views::iota(std::uint32_t{}, ts_query_pattern_count(reader.query.get()))) {
    reader.patterns.push_back(pattern_of(*reader.query, index));
  }
  return reader;
}
}
