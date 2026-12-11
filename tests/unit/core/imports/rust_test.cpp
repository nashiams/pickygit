#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
using Paths = std::vector<std::string>;

Paths found(const Paths& changed, const std::string& importer, const std::string& text) {
  return matched(Language::rust, changed, importer, text);
}

Candidate full(const std::string& text) { return Candidate{.match = Match::path, .text = text}; }

Candidate tail(const std::string& text) { return Candidate{.match = Match::suffix, .text = text}; }
}

TEST_CASE("mod x gives x.rs then x/mod.rs in the declaring file's module folder") {
  CHECK(candidates(Language::rust, "src/lib.rs", "mod x") ==
        Import{full("src/x.rs"), full("src/x/mod.rs")});
  CHECK(candidates(Language::rust, "src/a/mod.rs", "mod x") ==
        Import{full("src/a/x.rs"), full("src/a/x/mod.rs")});
  CHECK(candidates(Language::rust, "src/main.rs", "mod x") ==
        Import{full("src/x.rs"), full("src/x/mod.rs")});
  CHECK(candidates(Language::rust, "src/a.rs", "mod x") ==
        Import{full("src/a/x.rs"), full("src/a/x/mod.rs")});
  CHECK(candidates(Language::rust, "lib.rs", "mod x") == Import{full("x.rs"), full("x/mod.rs")});
  CHECK(candidates(Language::rust, "tool.rs", "mod x") ==
        Import{full("tool/x.rs"), full("tool/x/mod.rs")});
}

TEST_CASE("build.rs and files directly in bin, tests, examples or benches are crate roots") {
  for (const std::string root : {"build.rs", "a/build.rs", "src/bin/tool.rs", "bin/tool.rs",
                                 "tests/it.rs", "a/tests/it.rs", "examples/e.rs", "benches/b.rs"}) {
    CAPTURE(root);
    const std::string folder = root.substr(0, root.rfind('/') + 1);
    CHECK(candidates(Language::rust, root, "mod x") ==
          Import{full(folder + "x.rs"), full(folder + "x/mod.rs")});
  }
  CHECK(candidates(Language::rust, "src/xbin/tool.rs", "mod x") ==
        Import{full("src/xbin/tool/x.rs"), full("src/xbin/tool/x/mod.rs")});
  CHECK(candidates(Language::rust, "tests/sub/it.rs", "mod x") ==
        Import{full("tests/sub/it/x.rs"), full("tests/sub/it/x/mod.rs")});
  CHECK(candidates(Language::rust, "src/bin.rs", "mod x") ==
        Import{full("src/bin/x.rs"), full("src/bin/x/mod.rs")});
}

TEST_CASE("mod helper in src/bin/tool.rs finds src/bin/helper.rs") {
  CHECK(found({"src/bin/helper.rs", "src/bin/tool/helper.rs"}, "src/bin/tool.rs", "mod helper") ==
        Paths{"src/bin/helper.rs"});
}

TEST_CASE("mod common in tests/it.rs finds tests/common.rs") {
  CHECK(found({"tests/common.rs", "tests/it/common.rs"}, "tests/it.rs", "mod common") ==
        Paths{"tests/common.rs"});
  CHECK(found({"tests/common/mod.rs"}, "tests/it.rs", "mod common") ==
        Paths{"tests/common/mod.rs"});
}

TEST_CASE("mod x in src/lib.rs finds src/x.rs, or else src/x/mod.rs") {
  CHECK(found({"src/x.rs", "src/x/mod.rs", "x.rs"}, "src/lib.rs", "mod x") == Paths{"src/x.rs"});
  CHECK(found({"src/x/mod.rs", "src/y/x.rs"}, "src/lib.rs", "mod x") == Paths{"src/x/mod.rs"});
}

TEST_CASE("mod x in src/a.rs finds src/a/x.rs") {
  CHECK(found({"src/x.rs", "src/a/x.rs"}, "src/a.rs", "mod x") == Paths{"src/a/x.rs"});
  CHECK(found({"src/amod.rs", "src/a/x/mod.rs"}, "src/a.rs", "mod x") == Paths{"src/a/x/mod.rs"});
}

TEST_CASE("use crate gives suffix candidates for each leading part, longest first") {
  CHECK(candidates(Language::rust, "src/lib.rs", "crate::a::b") ==
        Import{tail("a/b.rs"), tail("a/b/mod.rs"), tail("a.rs"), tail("a/mod.rs")});
  CHECK(candidates(Language::rust, "src/lib.rs", "crate::a::b::C") ==
        Import{tail("a/b/C.rs"), tail("a/b/C/mod.rs"), tail("a/b.rs"), tail("a/b/mod.rs"),
               tail("a.rs"), tail("a/mod.rs")});
}

TEST_CASE("use crate::a::b prefers src/a/b.rs over src/a.rs, and falls back to src/a.rs") {
  CHECK(found({"src/a.rs", "src/a/b.rs"}, "src/lib.rs", "crate::a::b") == Paths{"src/a/b.rs"});
  CHECK(found({"src/a.rs", "src/xa/b.rs"}, "src/lib.rs", "crate::a::b") == Paths{"src/a.rs"});
  CHECK(found({"src/a/mod.rs", "src/a/b/mod.rs"}, "src/lib.rs", "crate::a::b") ==
        Paths{"src/a/b/mod.rs"});
}
}
