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

using Imports = std::vector<Import>;
}

TEST_CASE("mod x gives x.rs then x/mod.rs in the declaring file's module folder") {
  CHECK(candidates(Language::rust, "src/lib.rs", "mod x") ==
        Imports{{full("src/x.rs"), full("src/x/mod.rs")}});
  CHECK(candidates(Language::rust, "src/a/mod.rs", "mod x") ==
        Imports{{full("src/a/x.rs"), full("src/a/x/mod.rs")}});
  CHECK(candidates(Language::rust, "src/main.rs", "mod x") ==
        Imports{{full("src/x.rs"), full("src/x/mod.rs")}});
  CHECK(candidates(Language::rust, "src/a.rs", "mod x") ==
        Imports{{full("src/a/x.rs"), full("src/a/x/mod.rs")}});
  CHECK(candidates(Language::rust, "lib.rs", "mod x") == Imports{{full("x.rs"), full("x/mod.rs")}});
  CHECK(candidates(Language::rust, "tool.rs", "mod x") ==
        Imports{{full("tool/x.rs"), full("tool/x/mod.rs")}});
}

TEST_CASE("build.rs and files directly in bin, tests, examples or benches are crate roots") {
  for (const std::string root : {"build.rs", "a/build.rs", "src/bin/tool.rs", "bin/tool.rs",
                                 "tests/it.rs", "a/tests/it.rs", "examples/e.rs", "benches/b.rs"}) {
    CAPTURE(root);
    const std::string folder = root.substr(0, root.rfind('/') + 1);
    CHECK(candidates(Language::rust, root, "mod x") ==
          Imports{{full(folder + "x.rs"), full(folder + "x/mod.rs")}});
  }
  CHECK(candidates(Language::rust, "src/xbin/tool.rs", "mod x") ==
        Imports{{full("src/xbin/tool/x.rs"), full("src/xbin/tool/x/mod.rs")}});
  CHECK(candidates(Language::rust, "tests/sub/it.rs", "mod x") ==
        Imports{{full("tests/sub/it/x.rs"), full("tests/sub/it/x/mod.rs")}});
  CHECK(candidates(Language::rust, "src/bin.rs", "mod x") ==
        Imports{{full("src/bin/x.rs"), full("src/bin/x/mod.rs")}});
}

TEST_CASE("a file whose name only ends like a crate root is a module") {
  for (const std::string importer :
       {"src/amod.rs", "src/xmod.rs", "src/alib.rs", "src/amain.rs", "src/abuild.rs"}) {
    CAPTURE(importer);
    const std::string folder = importer.substr(0, importer.size() - 3) + "/";
    CHECK(candidates(Language::rust, importer, "mod x") ==
          Imports{{full(folder + "x.rs"), full(folder + "x/mod.rs")}});
  }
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

TEST_CASE("a use tree matches each of its leaves") {
  CHECK(found({"src/a/b.rs", "src/a/c/d.rs", "src/a/c.rs"}, "src/lib.rs", "crate::a::{b,c::d}") ==
        Paths{"src/a/b.rs", "src/a/c/d.rs"});
}

TEST_CASE("only a text that starts with mod and a space is a mod") {
  CHECK(found({"src/a.rs"}, "src/lib.rs", "mod_a").empty());
}

TEST_CASE("use crate::a::b prefers src/a/b.rs over src/a.rs, and falls back to src/a.rs") {
  CHECK(found({"src/a.rs", "src/a/b.rs"}, "src/lib.rs", "crate::a::b") == Paths{"src/a/b.rs"});
  CHECK(found({"src/a.rs", "src/xa/b.rs"}, "src/lib.rs", "crate::a::b") == Paths{"src/a.rs"});
  CHECK(found({"src/a/mod.rs", "src/a/b/mod.rs"}, "src/lib.rs", "crate::a::b") ==
        Paths{"src/a/b/mod.rs"});
}

TEST_CASE("each leaf of a use tree finds its longest module, x.rs before x/mod.rs") {
  CHECK(found({"src/a.rs", "src/a/mod.rs", "src/a/b/c.rs", "src/c.rs"}, "src/lib.rs",
              "crate::a::{b::c,d}") == Paths{"src/a.rs", "src/a/b/c.rs"});
  CHECK(found({"src/a/b/mod.rs", "src/a/b.rs", "src/a/mod.rs"}, "src/lib.rs", "crate::a::b::e") ==
        Paths{"src/a/b.rs"});
}

TEST_CASE("self and * in a use tree stand for the module before them") {
  const Paths changed{"src/a/self.rs", "src/a/*.rs", "src/a/b.rs", "src/a.rs"};
  CHECK(found(changed, "src/lib.rs", "crate::a::{self,b}") == Paths{"src/a/b.rs", "src/a.rs"});
  CHECK(found(changed, "src/lib.rs", "crate::a::*") == Paths{"src/a.rs"});
  CHECK(found(changed, "src/lib.rs", "crate::a::{*}") == Paths{"src/a.rs"});
  CHECK(found(changed, "src/lib.rs", "crate::a::{*,b}") == Paths{"src/a/b.rs", "src/a.rs"});
}

TEST_CASE("nested use lists go back to their own prefix after each item") {
  const Paths changed{"src/a/b.rs", "src/a.rs", "src/x.rs"};
  CHECK(found(changed, "src/lib.rs", "crate::{a::{b,x}}") == Paths{"src/a/b.rs", "src/a.rs"});
  CHECK(found(changed, "src/lib.rs", "crate::{a::{b},x}") == Paths{"src/a/b.rs", "src/x.rs"});
  CHECK(found(changed, "src/lib.rs", "crate::{a::{b,x},x}") ==
        Paths{"src/a/b.rs", "src/a.rs", "src/x.rs"});
  CHECK(found(changed, "src/lib.rs", "crate::a::{b,x}") == Paths{"src/a/b.rs", "src/a.rs"});
  CHECK(found(changed, "src/lib.rs", "{crate::x,crate::a::{b}}") ==
        Paths{"src/a/b.rs", "src/x.rs"});
}

TEST_CASE("an empty item or list in a use tree finds nothing") {
  const Paths changed{"src/a/b.rs", "src/a.rs"};
  CHECK(found(changed, "src/lib.rs", "crate::a::{b,}") == Paths{"src/a/b.rs"});
  CHECK(found(changed, "src/lib.rs", "crate::a::{}").empty());
  CHECK(found(changed, "src/lib.rs", "").empty());
}

TEST_CASE("only paths that start with crate are looked up") {
  const Paths changed{"src/r.rs", "src/s.rs", "src/io.rs", "src/z.rs"};
  CHECK(found(changed, "src/lib.rs", "{crate::r,std::s}") == Paths{"src/r.rs"});
  CHECK(found(changed, "src/lib.rs", "std::io::{self,Write}").empty());
  CHECK(found(changed, "src/lib.rs", "super::z").empty());
  CHECK(found(changed, "src/lib.rs", "::{crate::r,s}") == Paths{"src/r.rs"});
  CHECK(found(changed, "src/lib.rs", "self::crate::r").empty());
  CHECK(found({"src/helper.rs", "src/a.rs"}, "src/lib.rs", "{crate_utils::helper,crates::a}")
            .empty());
}

TEST_CASE("a closing brace with no open list goes back to the root") {
  CHECK(found({"src/a.rs", "src/b.rs"}, "src/lib.rs", "crate::a},crate::b}") ==
        Paths{"src/a.rs", "src/b.rs"});
}
}
