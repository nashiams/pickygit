#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
using Paths = std::vector<std::string>;

Candidate full(const std::string& text) { return Candidate{.match = Match::path, .text = text}; }

Candidate tail(const std::string& text) { return Candidate{.match = Match::suffix, .text = text}; }
}

TEST_CASE("a quoted include gives the path from the including file's folder, then a suffix") {
  CHECK(candidates(Language::cpp, "src/app/main.cpp", "\"core/base.hpp\"") ==
        std::vector<Import>{{full("src/app/core/base.hpp"), tail("core/base.hpp")}});
  CHECK(candidates(Language::cpp, "a/b/m.cpp", "\"../x.hpp\"") ==
        std::vector<Import>{{full("a/x.hpp"), tail("../x.hpp")}});
  CHECK(candidates(Language::cpp, "a/b/m.cpp", "\"./x.hpp\"") ==
        std::vector<Import>{{full("a/b/x.hpp"), tail("./x.hpp")}});
  CHECK(candidates(Language::cpp, "m.cpp", "\"../x.hpp\"") ==
        std::vector<Import>{{tail("../x.hpp")}});
}

TEST_CASE("an angle include is one suffix candidate of its text") {
  CHECK(candidates(Language::cpp, "src/app/main.cpp", "<vector>") ==
        std::vector<Import>{{tail("vector")}});
  CHECK(candidates(Language::cpp, "src/app/main.cpp", "<core/base.hpp>") ==
        std::vector<Import>{{tail("core/base.hpp")}});
}

TEST_CASE("an include too short to hold its delimiters gives no candidates") {
  CHECK(candidates(Language::cpp, "a/m.cpp", "").empty());
  CHECK(candidates(Language::cpp, "a/m.cpp", "\"").empty());
  CHECK(candidates(Language::cpp, "a/m.cpp", "<>") == std::vector<Import>{{tail("")}});
}

TEST_CASE("#include \"core/base.hpp\" finds src/core/include/core/base.hpp") {
  CHECK(matched(Language::cpp,
                {"src/core/include/core/base.hpp", "src/core/base.cpp", "src/xcore/base.hpp"},
                "src/app/main.cpp",
                "\"core/base.hpp\"") == Paths{"src/core/include/core/base.hpp"});
}

TEST_CASE("<vector> finds nothing") {
  CHECK(matched(Language::cpp, {"src/core/include/core/base.hpp", "src/vector.cpp"},
                "src/app/main.cpp", "<vector>")
            .empty());
}

TEST_CASE("#include \"../x.hpp\" in a/b/m.cpp finds a/x.hpp") {
  CHECK(matched(Language::cpp, {"a/x.hpp", "x.hpp", "c/x.hpp"}, "a/b/m.cpp", "\"../x.hpp\"") ==
        Paths{"a/x.hpp"});
}

TEST_CASE("a quoted include finds the file next to the includer before any other") {
  CHECK(matched(Language::cpp, {"a/x.hpp", "b/x.hpp"}, "a/m.cpp", "\"x.hpp\"") == Paths{"a/x.hpp"});
  CHECK(matched(Language::cpp, {"b/x.hpp", "c/x.hpp"}, "a/m.cpp", "\"x.hpp\"") ==
        Paths{"b/x.hpp", "c/x.hpp"});
  CHECK(matched(Language::cpp, {"a/x.hpp", "b/x.hpp"}, "a/m.cpp", "<x.hpp>") ==
        Paths{"a/x.hpp", "b/x.hpp"});
}
}
