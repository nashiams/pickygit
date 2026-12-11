#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> python(const std::vector<std::string>& imports) {
  return Code{.language = Language::python, .imports = imports};
}
}

TEST_CASE("every python import form gives its module, in order") {
  CHECK(code_of("p/q.py",
                "import a.b\n"
                "import a.b as c, d\n"
                "from e.f import g\n"
                "from . import h, i as j\n"
                "from .k import l\n"
                "from .. import (m, n)\n"
                "from ...o.p import *\n"
                "from __future__ import annotations\n"
                "from .r import s, t\n"
                "def f():\n    import u\n") ==
        python({"a.b", "a.b", "d", "e.f", ".h", ".i", ".k", "..m", "..n", "...o.p", ".r", "u"}));
}

TEST_CASE("from . import * names no module") {
  CHECK(code_of("p/q.py", "from . import *\nfrom .. import *\n") == python({}));
}

TEST_CASE("a python file with a syntax error keeps the imports outside the error") {
  CHECK(code_of("p/q.py", "import a\nf(( g(1)\nimport b\n") == python({"a"}));
  CHECK(code_of("p/q.py", "import a\n)))\nfrom . import b\n") == python({"a", ".b"}));
}

TEST_CASE("a python file with no imports is still code") {
  CHECK(code_of("p/q.py", "x = 1\n") == python({}));
  CHECK(code_of("p/q.py", "") == python({}));
}

TEST_CASE("names that only end like the python extension are not parsed") {
  CHECK(code_of("p/xpy", "import a\n") == std::nullopt);
  CHECK(code_of("p/x.pyc", "import a\n") == std::nullopt);
}
}
