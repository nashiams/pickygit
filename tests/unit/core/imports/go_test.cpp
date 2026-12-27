#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
using Paths = std::vector<std::string>;

const Language folder{.modules = Modules::folder};

Paths found(const Paths& changed, const std::string& path) {
  return matched(changed, "cmd/main.go", path);
}
}

TEST_CASE("an import path is one package candidate") {
  CHECK(candidates(folder, "cmd/main.go", "example.com/m/internal/foo") ==
        std::vector<Import>{
            {Candidate{.match = Match::package, .text = "example.com/m/internal/foo"}}});
}

TEST_CASE("an import path finds every go file in a folder that ends it at a slash") {
  const Paths changed{"internal/foo/a.go",     "internal/foo/b.go",      "internal/xfoo/a.go",
                      "internal/foo/sub/c.go", "internal/foo/notes.txt", "internal/foo/mango",
                      "internal/foo.go",       "internal/foo/a.golden",  "internal/foo/a.go.txt"};
  CHECK(found(changed, "example.com/m/internal/foo") ==
        Paths{"internal/foo/a.go", "internal/foo/b.go"});
}

TEST_CASE("the folder may be the whole import path, or any tail of it") {
  CHECK(found({"example.com/m/foo/a.go", "m/foo/b.go", "foo/c.go", "oo/d.go"},
              "example.com/m/foo") == Paths{"example.com/m/foo/a.go", "m/foo/b.go", "foo/c.go"});
}

TEST_CASE("a go file in the repo root matches no import path") {
  CHECK(found({"a.go", "x/b.go"}, "x") == Paths{"x/b.go"});
  CHECK(found({"a.go"}, "m").empty());
  CHECK(found({"a.go"}, "").empty());
}

TEST_CASE("a go import does not match file paths, and a file import does not match packages") {
  CHECK(found({"internal/foo", "internal/foo.go"}, "internal/foo").empty());
  CHECK(matched({"internal/foo/a.go"}, "x.cpp", "<internal/foo>").empty());
}
}
