#pragma once
#include <tree_sitter/api.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit::lang_detail {
struct QueryFree {
  void operator()(auto query) const { ts_query_delete(query); }
};

enum class Role { string, text, name, test, reparse, drop, list, skip, attached, to };

struct Test {
  std::uint32_t capture{};
  std::string text{};
  bool equal{};
};

struct Pattern {
  std::string prefix{};
  std::vector<Test> tests{};
};

struct Reader {
  Language language{};
  std::vector<std::string_view> extensions{};
  const TSLanguage& grammar;
  bool defused{};
  std::string_view raw{};
  std::unique_ptr<TSQuery, QueryFree> query;
  std::vector<Role> roles{};
  std::vector<Pattern> patterns{};
};

Reader compiled(Language language, std::vector<std::string_view> extensions,
                const TSLanguage& grammar, std::string_view source, bool defused,
                std::string_view raw = {});
std::vector<std::string> imports_of(const Reader& reader, std::string_view text);
}
