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

Candidate full(const std::string& text) { return Candidate{.match = Match::path, .text = text}; }

Candidate tail(const std::string& text) { return Candidate{.match = Match::suffix, .text = text}; }
}

TEST_CASE("a dotted name gives a/b.py then a/b/__init__.py") {
  CHECK(candidates(Language::python, "p/q.py", "a.b") ==
        Import{tail("a/b.py"), tail("a/b/__init__.py")});
  CHECK(candidates(Language::python, "p/q.py", "a") == Import{tail("a.py"), tail("a/__init__.py")});
}

TEST_CASE("leading dots climb from the importer's folder into full paths") {
  CHECK(candidates(Language::python, "p/r/q.py", ".a.b") ==
        Import{full("p/r/a/b.py"), full("p/r/a/b/__init__.py")});
  CHECK(candidates(Language::python, "p/r/q.py", "..x") ==
        Import{full("p/x.py"), full("p/x/__init__.py")});
  CHECK(candidates(Language::python, "p/r/q.py", "...x") ==
        Import{full("x.py"), full("x/__init__.py")});
  CHECK(candidates(Language::python, "q.py", ".x") == Import{full("x.py"), full("x/__init__.py")});
  CHECK(candidates(Language::python, "p/r/q.py", ".") ==
        Import{full("p/r.py"), full("p/r/__init__.py")});
  CHECK(candidates(Language::python, "p/r/q.py", "..") ==
        Import{full("p.py"), full("p/__init__.py")});
}

TEST_CASE("climbing above the repo root gives no candidates") {
  CHECK(candidates(Language::python, "p/r/q.py", "....x").empty());
  CHECK(candidates(Language::python, "q.py", "..x").empty());
}

TEST_CASE("import a.b finds src/a/b.py, and else src/a/b/__init__.py") {
  CHECK(found({"src/a/b.py", "src/a/b/__init__.py"}, "app/m.py", "a.b") == Paths{"src/a/b.py"});
  CHECK(found({"src/a/b/__init__.py", "src/xa/b.py"}, "app/m.py", "a.b") ==
        Paths{"src/a/b/__init__.py"});
}

TEST_CASE("from .a import b in p/q.py finds p/a.py") {
  CHECK(found({"p/a.py", "a.py", "p/b.py"}, "p/q.py", ".a") == Paths{"p/a.py"});
}

TEST_CASE("from .. import x in p/r/q.py finds p/x.py") {
  CHECK(found({"p/x.py", "p/r/x.py", "x.py"}, "p/r/q.py", "..x") == Paths{"p/x.py"});
  CHECK(found({"p/x/__init__.py", "p/r/x.py"}, "p/r/q.py", "..x") == Paths{"p/x/__init__.py"});
}
}
