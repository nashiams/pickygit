#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
using Paths = std::vector<std::string>;

Paths found(const Paths& changed, const std::string& importer, const std::string& module) {
  return matched(Language::python, changed, importer, module);
}

Candidate tail(const std::string& text) { return Candidate{.match = Match::suffix, .text = text}; }

using Imports = std::vector<Import>;
}

TEST_CASE("a dotted name gives a/b.py then a/b/__init__.py") {
  CHECK(candidates(Language::python, "p/q.py", "a.b") ==
        Imports{{tail("a/b.py"), tail("a/b/__init__.py")}});
  CHECK(candidates(Language::python, "p/q.py", "a") ==
        Imports{{tail("a.py"), tail("a/__init__.py")}});
}

TEST_CASE("leading dots climb from the importer's folder into full paths") {
  CHECK(found({"x/p/r/a/b.py", "p/r/a/b.py", "p/r/a/b/__init__.py"}, "p/r/q.py", ".a.b") ==
        Paths{"p/r/a/b.py"});
  CHECK(found({"r/a/b.py", "p/r/a/b/__init__.py"}, "p/r/q.py", ".a.b") ==
        Paths{"p/r/a/b/__init__.py"});
  CHECK(found({"p/rx.py", "p/r/x.py", "x.py"}, "p/r/q.py", ".x") == Paths{"p/r/x.py"});
  CHECK(found({"p/x.py", "x.py"}, "p/r/q.py", "...x") == Paths{"x.py"});
  CHECK(found({"a/x.py", "x.py", "x/__init__.py"}, "q.py", ".x") == Paths{"x.py"});
  CHECK(found({"p/r/__init__.py", "p/r.py", "r.py"}, "p/r/q.py", ".") == Paths{"p/r/__init__.py"});
  CHECK(found({"p/r/__init__.py", "r/__init__.py"}, "p/r/q.py", ".") == Paths{"p/r/__init__.py"});
  CHECK(found({"p/__init__.py", "p.py", "p/r/__init__.py"}, "p/r/q.py", "..") ==
        Paths{"p/__init__.py"});
  CHECK(found({"__init__.py", "p.py"}, "q.py", ".") == Paths{"__init__.py"});
  CHECK(found({"__init__.py", "a.py"}, "a/q.py", "..") == Paths{"__init__.py"});
}

TEST_CASE("a comma list gives each name's candidates, in order") {
  CHECK(candidates(Language::python, "p/q.py", "a.b,c") ==
        Imports{{tail("a/b.py"), tail("a/b/__init__.py")}, {tail("c.py"), tail("c/__init__.py")}});
}

TEST_CASE("a relative comma list climbs once and finds each name") {
  CHECK(found({"p/m.py", "p/n/o.py", "p/r/m.py", "n/o.py"}, "p/r/q.py", "..m,n.o") ==
        Paths{"p/m.py", "p/n/o.py"});
  CHECK(found({"a/m.py", "m.py", "n/__init__.py"}, "q.py", ".m,n") ==
        Paths{"m.py", "n/__init__.py"});
  CHECK(found({"p/a.py", "a.py", "p/b.py", "p/c/__init__.py"}, "p/q.py", ".a,b,c,a") ==
        Paths{"p/a.py", "p/b.py", "p/c/__init__.py"});
}

TEST_CASE("climbing above the repo root gives no candidates") {
  CHECK(candidates(Language::python, "p/r/q.py", "....x").empty());
  CHECK(candidates(Language::python, "q.py", "..x").empty());
  CHECK(candidates(Language::python, "q.py", "..x,y").empty());
}

TEST_CASE("import a.b finds src/a/b.py, and else src/a/b/__init__.py") {
  CHECK(found({"src/a/b.py", "src/a/b/__init__.py"}, "app/m.py", "a.b") == Paths{"src/a/b.py"});
  CHECK(found({"src/a/b/c.py", "src/a/b.c.py"}, "app/m.py", "a.b.c") == Paths{"src/a/b/c.py"});
  CHECK(found({"src/a/b/__init__.py", "src/xa/b.py"}, "app/m.py", "a.b") ==
        Paths{"src/a/b/__init__.py"});
}

TEST_CASE("from .a import b in p/q.py finds p/a.py") {
  CHECK(found({"p/a.py", "a.py", "p/b.py"}, "p/q.py", ".a") == Paths{"p/a.py"});
}

TEST_CASE("from .. import x in p/r/q.py finds p/x.py") {
  CHECK(found({"p/x.py", "p/r/x.py", "x.py"}, "p/r/q.py", "..x") == Paths{"p/x.py"});
  CHECK(found({"p/x.py", "p/y/__init__.py", "p/r/y.py"}, "p/r/q.py", "..x,y") ==
        Paths{"p/x.py", "p/y/__init__.py"});
  CHECK(found({"p/x/__init__.py", "p/r/x.py"}, "p/r/q.py", "..x") == Paths{"p/x/__init__.py"});
}
}
