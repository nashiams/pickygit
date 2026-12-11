#pragma once
#include <tree_sitter/api.h>

#include <cstddef>
#include <memory>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pickygit::lang_detail {
struct TreeFree {
  void operator()(auto tree) const { ts_tree_delete(tree); }
};
using Tree = std::unique_ptr<TSTree, TreeFree>;

class Cursor {
 public:
  explicit Cursor(TSNode root) : cursor_(ts_tree_cursor_new(root)) {}
  Cursor(const Cursor&) = delete;
  Cursor& operator=(const Cursor&) = delete;
  ~Cursor() { ts_tree_cursor_delete(&cursor_); }

  void walk(auto&& enter) {
    const std::size_t nodes = ts_node_descendant_count(ts_tree_cursor_current_node(&cursor_));
    TSNode previous{};
    bool fresh = true;
    for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, nodes + nodes)) {
      const TSNode node = ts_tree_cursor_current_node(&cursor_);
      if (fresh && enter(node, previous) && ts_tree_cursor_goto_first_child(&cursor_)) {
        previous = TSNode{};
        continue;
      }
      previous = ts_node_is_extra(node) ? previous : node;
      fresh = ts_tree_cursor_goto_next_sibling(&cursor_);
      if (!fresh && !ts_tree_cursor_goto_parent(&cursor_)) {
        return;
      }
    }
  }

 private:
  TSTreeCursor cursor_;
};

struct Found {
  TSNode node{};
  TSNode previous{};
};

Tree parse(const TSLanguage& grammar, std::string_view text);
std::string without_unclosed_comments(std::string_view text);
std::vector<Found> nodes_of(const Tree& tree, std::span<const std::string_view> types);
std::vector<TSNode> children_of(TSNode node);
TSNode first_named(TSNode node);
bool is(TSNode node, std::string_view type);
bool broken(TSNode node);
TSNode field(TSNode node, std::string_view name);
std::string text_of(TSNode node, std::string_view text);
std::string inside_quotes(TSNode node, std::string_view text);
std::vector<std::string> typescript_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> cpp_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> rust_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> python_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> go_imports(const TSLanguage& grammar, std::string_view text);
}
