#pragma once
#include <tree_sitter/api.h>

#include <cstdint>
#include <memory>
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

  TSNode at(std::uint32_t descendant) {
    ts_tree_cursor_goto_descendant(&cursor_, descendant);
    return ts_tree_cursor_current_node(&cursor_);
  }

  TSNode next() {
    return ts_tree_cursor_goto_next_sibling(&cursor_) ? ts_tree_cursor_current_node(&cursor_)
                                                      : TSNode{};
  }

  TSNode previous() {
    return ts_tree_cursor_goto_previous_sibling(&cursor_) ? ts_tree_cursor_current_node(&cursor_)
                                                          : TSNode{};
  }

 private:
  TSTreeCursor cursor_;
};

struct Found {
  TSNode node{};
  std::uint32_t index{};
};

Tree parse(const TSLanguage& grammar, std::string_view text);
std::vector<Found> nodes_of(const Tree& tree, std::span<const std::string_view> types);
bool is(TSNode node, std::string_view type);
bool broken(TSNode node);
bool spells(TSNode node, std::string_view text, std::string_view word);
TSNode field(TSNode node, std::string_view name);
std::string text_of(TSNode node, std::string_view text);
std::string inside_quotes(TSNode node, std::string_view text);
std::vector<std::string> typescript_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> cpp_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> rust_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> python_imports(const TSLanguage& grammar, std::string_view text);
std::vector<std::string> go_imports(const TSLanguage& grammar, std::string_view text);
}
