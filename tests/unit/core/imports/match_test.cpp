#include <doctest/doctest.h>

#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
Candidate full(const std::string& text) { return Candidate{.match = Match::path, .text = text}; }

Candidate tail(const std::string& text) { return Candidate{.match = Match::suffix, .text = text}; }

std::vector<std::uint32_t> matches(const std::vector<std::string>& paths, const Import& import) {
  const PathIndex index = index_paths(paths, std::vector<bool>(paths.size()));
  std::set<std::uint32_t> found;
  for (const std::span<const PathKey> range : ranges_of(index, import)) {
    for (const PathKey& key : range) {
      found.insert(key.path);
    }
  }
  return {found.begin(), found.end()};
}

using Edges = std::vector<std::uint32_t>;

const std::vector<std::string> changed{"src/core/include/core/base.hpp", "src/xcore/base.hpp",
                                       "app/main.cpp"};
}

TEST_CASE("a suffix matches a changed path right after a slash, or as the whole path") {
  CHECK(matches(changed, {tail("core/base.hpp")}) == Edges{0});
  CHECK(matches(changed, {tail("include/core/base.hpp")}) == Edges{0});
  CHECK(matches(changed, {tail("src/core/include/core/base.hpp")}) == Edges{0});
  CHECK(matches(changed, {tail("src/xcore/base.hpp")}) == Edges{1});
  CHECK(matches(changed, {tail("xcore/base.hpp")}) == Edges{1});
  CHECK(matches(changed, {tail("ore/base.hpp")}).empty());
  CHECK(matches(changed, {tail("/base.hpp")}).empty());
  CHECK(matches(changed, {tail("src/core")}).empty());
  CHECK(matches(changed, {tail("include")}).empty());
}

TEST_CASE("a full path matches only the changed path it equals") {
  CHECK(matches(changed, {full("src/xcore/base.hpp")}) == Edges{1});
  CHECK(matches(changed, {full("src/core/include/core/base.hpp")}) == Edges{0});
  CHECK(matches(changed, {full("core/base.hpp")}).empty());
  CHECK(matches(changed, {full("base.hpp")}).empty());
  CHECK(matches(changed, {full("src/xcore")}).empty());
}

TEST_CASE("the first candidate that matches wins, with every file it matches") {
  CHECK(matches(changed, {full("lib/none.hpp"), tail("base.hpp")}) == Edges{0, 1});
  CHECK(matches(changed, {tail("core/base.hpp"), tail("base.hpp")}) == Edges{0});
  CHECK(matches(changed, {full("src/xcore/base.hpp"), full("src/core/include/core/base.hpp")}) ==
        Edges{1});
  CHECK(matches(changed, {tail("none.hpp"), full("base.hpp")}).empty());
  CHECK(matches(changed, {}).empty());
}

TEST_CASE("an empty path is a file that is absent, and nothing matches it") {
  const std::vector<std::string> absent{"", "a/b.hpp", "", "main.cpp"};
  CHECK(matches(absent, {tail(""), tail("b.hpp")}) == Edges{1});
  CHECK(matches(absent, {full(""), full("a/b.hpp")}) == Edges{1});
  CHECK(matches(absent, {tail("main.cpp")}) == Edges{3});
}
}
