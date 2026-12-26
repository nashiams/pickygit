#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "syntax.hpp"

namespace pickygit::lang_detail {
namespace {
constexpr auto role_names = std::to_array<std::string_view>(
    {"string", "text", "name", "_", "reparse", "drop", "list", "skip", "attached", "to"});
constexpr auto forms =
    std::to_array<std::string_view>({R"("eq?"@"))", R"("not-eq?"@"))", R"("set!""prefix""))"});

using Tree = std::unique_ptr<TSTree, decltype([](auto tree) { ts_tree_delete(tree); })>;
using Span = std::pair<std::uint32_t, std::uint32_t>;

struct Capture {
  TSNode node{};
  Role role{};
  std::uint32_t id{};
};

struct Match {
  std::uint32_t pattern{};
  std::vector<Capture> captures{};
};

struct Found {
  std::uint32_t at{};
  std::string import{};
};

struct Read {
  std::vector<Found> found{};
  std::vector<Span> again{};
};

using Marks = std::multimap<std::tuple<std::uint32_t, std::uint32_t, TSSymbol>, Capture>;

class Cursor {
 public:
  explicit Cursor(TSNode root) : cursor_(ts_tree_cursor_new(root)) {}
  Cursor(const Cursor&) = delete;
  Cursor& operator=(const Cursor&) = delete;
  ~Cursor() { ts_tree_cursor_delete(&cursor_); }

  void walk(auto&& enter) {
    const std::size_t nodes = ts_node_descendant_count(ts_tree_cursor_current_node(&cursor_));
    bool fresh = true;
    for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, nodes + nodes)) {
      if (fresh && enter(ts_tree_cursor_current_node(&cursor_)) &&
          ts_tree_cursor_goto_first_child(&cursor_)) {
        continue;
      }
      fresh = ts_tree_cursor_goto_next_sibling(&cursor_);
      if (!fresh && !ts_tree_cursor_goto_parent(&cursor_)) {
        return;
      }
    }
  }

 private:
  TSTreeCursor cursor_;
};

Tree parse(const TSLanguage& grammar, std::string_view text) {
  const std::unique_ptr<TSParser, decltype([](auto parser) { ts_parser_delete(parser); })> parser(
      ts_parser_new());
  PICKYGIT_ASSERT(ts_parser_set_language(parser.get(), &grammar));
  ts_parser_set_work_limit(parser.get(), (text.size() << 6U) + (std::size_t{1} << 10U));
  Tree tree(ts_parser_parse_string(parser.get(), nullptr, text.data(),
                                   static_cast<std::uint32_t>(text.size())));
  ts_parser_reset(parser.get());
  return Tree(tree ? tree.release() : ts_parser_parse_string(parser.get(), nullptr, nullptr, 0));
}

std::string without_unclosed_comments(std::string_view text) {
  std::string rewritten(text);
  const std::size_t closed = text.rfind("*/");
  for (const std::size_t at :
       std::views::iota(closed == std::string_view::npos ? 0 : closed + 2, text.size())) {
    if (text.substr(at).starts_with("/*")) {
      rewritten[at + 1] = '%';
    }
  }
  return rewritten;
}

std::string_view text_of(TSNode node, std::string_view text) {
  return text.substr(ts_node_start_byte(node), ts_node_end_byte(node) - ts_node_start_byte(node));
}

std::vector<TSNode> children_of(TSNode node) {
  std::vector<TSNode> children;
  Cursor(node).walk([&children, node](TSNode child) {
    children.push_back(child);
    return ts_node_eq(child, node);
  });
  return {std::next(children.begin()), children.end()};
}

Marks::key_type key_of(TSNode node) {
  return {ts_node_start_byte(node), ts_node_end_byte(node), ts_node_symbol(node)};
}

bool marked(const Marks& marks, TSNode node, Role role) {
  const auto [first, last] = marks.equal_range(key_of(node));
  return std::any_of(first, last, [node, role](const Marks::value_type& mark) {
    return mark.second.role == role && ts_node_eq(mark.second.node, node);
  });
}

void mark(Marks& marks, TSNode node, Role role) {
  if (!marked(marks, node, role)) {
    marks.emplace(key_of(node), Capture{.node = node, .role = role, .id = {}});
  }
}

std::string token(const TSQuery& query, TSQueryPredicateStep step) {
  if (step.type != TSQueryPredicateStepTypeString) {
    return step.type == TSQueryPredicateStepTypeCapture ? "@" : ")";
  }
  std::uint32_t length{};
  const std::string_view value{ts_query_string_value_for_id(&query, step.value_id, &length),
                               length};
  return '"' + std::string(value) + '"';
}

Pattern pattern_of(const TSQuery& query, std::uint32_t index) {
  std::uint32_t count{};
  const std::span<const TSQueryPredicateStep> steps{
      ts_query_predicates_for_pattern(&query, index, &count), count};
  Pattern pattern;
  std::vector<std::string> words;
  std::string form;
  for (const std::size_t at : std::views::iota(std::size_t{}, steps.size())) {
    const std::string word = token(query, steps[at]);
    form += words.size() == 2 ? word.substr(0, 1) : word;
    words.push_back(word);
    if (steps[at].type != TSQueryPredicateStepTypeDone) {
      continue;
    }
    PICKYGIT_ASSERT(std::ranges::contains(forms, form));
    const std::string value = words[2].substr(1, words[2].size() - 2);
    if (form == forms[2]) {
      pattern.prefix = value;
    } else {
      pattern.tests.push_back(
          Test{.capture = steps[at - 2].value_id, .text = value, .equal = form == forms[0]});
    }
    words.clear();
    form.clear();
  }
  return pattern;
}

std::optional<std::vector<Match>> matches_of(const Reader& reader, TSNode root,
                                             std::string_view text) {
  const std::unique_ptr<TSQueryCursor,
                        decltype([](auto cursor) { ts_query_cursor_delete(cursor); })>
      cursor(ts_query_cursor_new());
  ts_query_cursor_set_work_limit(cursor.get(), std::min(text.size() << 7U, std::size_t{1} << 26U));
  ts_query_cursor_exec(cursor.get(), reader.query.get(), root);
  std::vector<Match> matches;
  TSQueryMatch next{};
  const std::size_t bound = ts_node_descendant_count(root) * reader.patterns.size();
  for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, bound)) {
    if (!ts_query_cursor_next_match(cursor.get(), &next)) {
      return ts_query_cursor_did_exceed_work_limit(cursor.get())
                 ? std::nullopt
                 : std::optional(std::move(matches));
    }
    Match match{.pattern = next.pattern_index, .captures = {}};
    for (const TSQueryCapture& capture :
         std::span<const TSQueryCapture>(next.captures, next.capture_count)) {
      match.captures.push_back(
          Capture{.node = capture.node, .role = reader.roles[capture.index], .id = capture.index});
    }
    const auto holds = [&match, text](const Test& test) {
      return std::ranges::all_of(match.captures, [&test, text](const Capture& capture) {
        return capture.id != test.capture ||
               (text_of(capture.node, text) == test.text) == test.equal;
      });
    };
    if (std::ranges::all_of(reader.patterns[match.pattern].tests, holds)) {
      matches.push_back(std::move(match));
    }
  }
  return matches;
}

Marks marks_of(std::span<const Match> matches) {
  Marks marks;
  std::vector<std::pair<TSNode, TSNode>> pairs;
  for (const Match& match : matches) {
    TSNode attached{};
    for (const Capture& capture : match.captures) {
      mark(marks, capture.node, capture.role);
      attached = capture.role == Role::attached ? capture.node : attached;
      if (capture.role == Role::to) {
        pairs.emplace_back(attached, capture.node);
      }
    }
  }
  for (const auto& [attached, to] : pairs) {
    if (marked(marks, attached, Role::skip)) {
      mark(marks, to, Role::skip);
    }
  }
  return marks;
}

std::vector<std::uint32_t> set_aside(TSNode root) {
  std::vector<std::uint32_t> edges;
  Cursor(root).walk([&edges](TSNode node) {
    if (ts_node_is_error(node) && ts_node_is_extra(node)) {
      edges.push_back(ts_node_start_byte(node));
      edges.push_back(ts_node_end_byte(node));
    }
    return !ts_node_is_extra(node);
  });
  return edges;
}

bool inside(std::span<const std::uint32_t> edges, std::uint32_t at) {
  return (std::ranges::upper_bound(edges, at) - edges.begin()) % 2 == 1;
}

bool left_out(const Marks& marks, TSNode node) {
  if (ts_node_is_extra(node)) {
    return true;
  }
  if (!ts_node_is_named(node) || !ts_node_has_error(node) || marked(marks, node, Role::list)) {
    return false;
  }
  const std::vector<TSNode> children = children_of(node);
  return children.empty() || std::ranges::any_of(children, [&marks](TSNode child) {
           return ts_node_has_error(child) && !marked(marks, child, Role::list);
         });
}

std::string name_of(const Marks& marks, std::string_view raw, TSNode root, std::string_view text) {
  std::string name;
  Cursor(root).walk([&name, &marks, raw, text](TSNode node) {
    if (left_out(marks, node) || marked(marks, node, Role::drop)) {
      return false;
    }
    if (ts_node_child_count(node) == 0) {
      const std::string_view leaf =
          ts_node_is_named(node) ? text_of(node, text) : std::string_view(ts_node_type(node));
      name += leaf.starts_with(raw) ? leaf.substr(raw.size()) : leaf;
    }
    return true;
  });
  return name;
}

std::string spelled(const Reader& reader, const Marks& marks, const Capture& capture,
                    std::string_view text) {
  if (capture.role == Role::text) {
    return std::string(text_of(capture.node, text));
  }
  if (capture.role == Role::name) {
    return name_of(marks, reader.raw, capture.node, text);
  }
  std::string quoted;
  for (const TSNode child : children_of(capture.node)) {
    quoted += ts_node_is_named(child) ? text_of(child, text) : std::string_view();
  }
  return quoted;
}

std::optional<Read> read(const Reader& reader, std::string_view text, std::size_t& left) {
  const Tree tree =
      parse(reader.grammar, reader.defused ? without_unclosed_comments(text) : std::string(text));
  const TSNode root = ts_tree_root_node(tree.get());
  const std::optional<std::vector<Match>> matches = matches_of(reader, root, text);
  if (!matches) {
    return std::nullopt;
  }
  const Marks marks = marks_of(*matches);
  const std::vector<std::uint32_t> edges = set_aside(root);
  Read result;
  for (const Match& match : *matches) {
    if (std::ranges::any_of(match.captures, [&edges, &marks](const Capture& capture) {
          return inside(edges, ts_node_start_byte(capture.node)) ||
                 marked(marks, capture.node, Role::skip) ||
                 (capture.role <= Role::name && left_out(marks, capture.node));
        })) {
      continue;
    }
    std::string import = reader.patterns[match.pattern].prefix;
    std::size_t cost{};
    std::optional<std::uint32_t> at;
    for (const Capture& capture : match.captures) {
      if (capture.role == Role::reparse) {
        result.again.emplace_back(ts_node_start_byte(capture.node), ts_node_end_byte(capture.node));
      }
      if (capture.role <= Role::name) {
        import += spelled(reader, marks, capture, text);
        cost += ts_node_descendant_count(capture.node);
        at = ts_node_start_byte(capture.node);
      }
    }
    cost += import.size();
    if (cost > left) {
      return std::nullopt;
    }
    left -= cost;
    if (at) {
      result.found.push_back(Found{.at = *at, .import = import});
    }
  }
  return result;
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
        std::ranges::find(role_names, name.starts_with('_') ? "_" : name) - role_names.begin());
    PICKYGIT_ASSERT(known != role_names.size());
    reader.roles.push_back(static_cast<Role>(known));
  }
  for (const std::uint32_t index :
       std::views::iota(std::uint32_t{}, ts_query_pattern_count(reader.query.get()))) {
    reader.patterns.push_back(pattern_of(*reader.query, index));
  }
  return reader;
}

std::vector<std::string> imports_of(const Reader& reader, std::string_view text) {
  std::size_t left = text.size() << 3U;
  std::optional<Read> whole = read(reader, text, left);
  if (!whole) {
    return {};
  }
  for (const auto& [start, end] : whole->again) {
    const std::optional<Read> part = read(reader, text.substr(start, end - start), left);
    if (!part) {
      return {};
    }
    for (const Found& found : part->found) {
      whole->found.push_back(Found{.at = start, .import = found.import});
    }
  }
  std::ranges::stable_sort(whole->found, {}, [](const Found& found) { return found.at; });
  std::vector<std::string> imports(whole->found.size());
  std::ranges::transform(whole->found, imports.begin(),
                         [](const Found& found) { return found.import; });
  return imports;
}
}
