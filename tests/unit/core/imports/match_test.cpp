#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
Candidate full(const std::string& text) { return Candidate{.match = Match::path, .text = text}; }

Candidate tail(const std::string& text) { return Candidate{.match = Match::suffix, .text = text}; }

std::vector<std::uint32_t> edges(const std::vector<std::string>& paths, std::uint32_t importer,
                                 const std::vector<Import>& imports) {
  return imported(index_paths(paths), importer, imports);
}

using Edges = std::vector<std::uint32_t>;

const std::vector<std::string> changed{"src/core/include/core/base.hpp", "src/xcore/base.hpp",
                                       "app/main.cpp"};
}

TEST_CASE("a suffix matches a changed path right after a slash, or as the whole path") {
  CHECK(edges(changed, 2, {{tail("core/base.hpp")}}) == Edges{0});
  CHECK(edges(changed, 2, {{tail("include/core/base.hpp")}}) == Edges{0});
  CHECK(edges(changed, 2, {{tail("src/core/include/core/base.hpp")}}) == Edges{0});
  CHECK(edges(changed, 2, {{tail("src/xcore/base.hpp")}}) == Edges{1});
  CHECK(edges(changed, 2, {{tail("xcore/base.hpp")}}) == Edges{1});
  CHECK(edges(changed, 2, {{tail("ore/base.hpp")}}).empty());
  CHECK(edges(changed, 2, {{tail("/base.hpp")}}).empty());
  CHECK(edges(changed, 2, {{tail("src/core")}}).empty());
  CHECK(edges(changed, 2, {{tail("include")}}).empty());
}

TEST_CASE("a full path matches only the changed path it equals") {
  CHECK(edges(changed, 2, {{full("src/xcore/base.hpp")}}) == Edges{1});
  CHECK(edges(changed, 2, {{full("src/core/include/core/base.hpp")}}) == Edges{0});
  CHECK(edges(changed, 2, {{full("core/base.hpp")}}).empty());
  CHECK(edges(changed, 2, {{full("base.hpp")}}).empty());
  CHECK(edges(changed, 2, {{full("src/xcore")}}).empty());
}

TEST_CASE("the first candidate that matches wins, and the importer depends on all it matches") {
  CHECK(edges(changed, 2, {{full("lib/none.hpp"), tail("base.hpp")}}) == Edges{0, 1});
  CHECK(edges(changed, 2, {{tail("core/base.hpp"), tail("base.hpp")}}) == Edges{0});
  CHECK(edges(changed, 2, {{full("src/xcore/base.hpp"), full("src/core/include/core/base.hpp")}}) ==
        Edges{1});
  CHECK(edges(changed, 2, {{tail("none.hpp"), full("base.hpp")}}).empty());
  CHECK(edges(changed, 2, {}).empty());
}

TEST_CASE("each import adds its own matches, and the edges come sorted and once each") {
  CHECK(edges(changed, 2,
              {{full("src/xcore/base.hpp")},
               {tail("none.hpp")},
               {tail("core/base.hpp")},
               {tail("xcore/base.hpp"), tail("base.hpp")}}) == Edges{0, 1});
}

TEST_CASE("a file importing itself gives no edge") {
  CHECK(edges(changed, 0, {{tail("base.hpp")}}) == Edges{1});
  CHECK(edges(changed, 1, {{full("src/xcore/base.hpp")}}).empty());
  CHECK(edges(changed, 0, {{tail("core/base.hpp"), tail("xcore/base.hpp")}}).empty());
}

TEST_CASE("an empty path is a file that is absent, and nothing matches it") {
  const std::vector<std::string> absent{"", "a/b.hpp", "", "main.cpp"};
  CHECK(edges(absent, 3, {{tail(""), tail("b.hpp")}}) == Edges{1});
  CHECK(edges(absent, 3, {{full(""), full("a/b.hpp")}}) == Edges{1});
  CHECK(edges(absent, 1, {{tail("main.cpp")}}) == Edges{3});
}
}
