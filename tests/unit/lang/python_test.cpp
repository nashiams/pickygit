#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "changes.hpp"
#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> python(const std::vector<std::string>& imports) {
  return Code{.modules = Modules::dotted, .imports = imports};
}

}

TEST_CASE("every python import form gives its module, in order") {
  CHECK(languages().code_of("p/q.py",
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

TEST_CASE("a python name is built from its identifiers, without spacing or line breaks") {
  CHECK(languages().code_of("p/q.py",
                            "import a . b\n"
                            "from . a import b\n"
                            "import b.\\\n  c\n"
                            "from . . import d\n"
                            "from ... import e\n"
                            "from .. import (f, # g\n h)\n") ==
        python({"a.b", ".a", "b.c", "..d", "...e", "..f", "..h"}));
  CHECK(languages().code_of(
            "p/q.py", "from .\\\n a import b\nfrom . \\\n a import b\nfrom ..\\\n a import b\n") ==
        python({".a", ".a", "..a"}));
}

TEST_CASE("from . import * names the package its dots reach") {
  CHECK(languages().code_of("p/q.py", "from . import *\nfrom .. import *\n") ==
        python({".", ".."}));
}

TEST_CASE("comment lines keep every import around them, in and out of blocks") {
  CHECK(languages().code_of("p/q.py",
                            "import a\n# c\n# d\nimport b\ndef f():\n    import c\n# e\n    # g\n"
                            "    import d\n# h\nimport e\n") == python({"a", "b", "c", "d", "e"}));
}

TEST_CASE("a file nested 511 levels deep with a string at that depth keeps its imports") {
  std::string text = "import a\n";
  for (std::size_t depth = 0; depth < 511; ++depth) {
    text += std::string(depth, ' ') + "if x:\n";
  }
  text += std::string(511, ' ') + "x = \"y\"\nimport b\n";
  CHECK(languages().code_of("p/q.py", text) == python({"a", "b"}));
}

TEST_CASE("a /* with no */ after it is not defused in python") {
  CHECK(languages().code_of("p/q.py", "import a\n/*\nimport b\n") == python({"a"}));
}

TEST_CASE("twenty thousand names after one relative from each keep their import" *
          doctest::timeout(13)) {
  std::string text = "from . import a0";
  std::vector<std::string> imports{".a0"};
  for (int at = 1; at < 20000; ++at) {
    text += ", a" + std::to_string(at);
    imports.push_back(".a" + std::to_string(at));
  }
  CHECK(languages().code_of("p/q.py", text + "\n") == python(imports));
}

TEST_CASE("eight thousand dots before eight thousand names give no import" * doctest::timeout(13)) {
  std::string text = "from " + std::string(8000, '.') + " import a0";
  for (int at = 1; at < 8000; ++at) {
    text += ", a" + std::to_string(at);
  }
  CHECK(languages().code_of("p/q.py", text + "\n") == python({}));
}

TEST_CASE("twenty thousand line breaks inside the dots of twenty thousand names give no import" *
          doctest::timeout(15)) {
  std::string text = "from ." + times("\\\n", 20000) + ". import a0";
  for (int at = 1; at < 20000; ++at) {
    text += ", a" + std::to_string(at);
  }
  CHECK(languages().code_of("p/q.py", text + "\n") == python({}));
}

TEST_CASE("a run of twenty thousand open brackets counts as having no imports" *
          doctest::timeout(4)) {
  CHECK(languages().code_of("p/q.py", "import a\n" + std::string(20000, '(') + "\n# " +
                                          std::string(80000, 'x') + "\n") == python({}));
}

TEST_CASE("imports that cost eight times the file's size are kept, and one byte less drops them") {
  const std::string text =
      "from " + std::string(41, '.') + " import a0, a1, a2, a3, a4, a5, a6, a7, a8, a9\n#";
  std::vector<std::string> imports;
  for (int at = 0; at < 10; ++at) {
    imports.push_back(std::string(41, '.') + "a" + std::to_string(at));
  }
  CHECK(languages().code_of("p/q.py", text + std::string(15, 'x') + "\n") == python(imports));
  CHECK(languages().code_of("p/q.py", text + std::string(14, 'x') + "\n") == python({}));
}

}
