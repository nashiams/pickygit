#pragma once
#include <tree_sitter/api.h>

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
Tree parse(const TSLanguage& grammar, std::string_view text);
std::vector<TSNode> nodes_of(const Tree& tree, std::span<const std::string_view> types);
bool is(TSNode node, std::string_view type);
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
