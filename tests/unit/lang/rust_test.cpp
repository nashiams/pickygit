#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> rust(const std::vector<std::string>& imports) {
  return Code{.language = Language::rust, .imports = imports};
}

std::string times(const std::string& unit, int count) {
  std::string text;
  for (int at = 0; at < count; ++at) {
    text += unit;
  }
  return text;
}
}

TEST_CASE("every rust mod and use form gives its imports, in order") {
  CHECK(code_of("src/lib.rs",
                "mod a;\n"
                "pub mod b;\n"
                "use crate::h;\n"
                "use crate::i::{j, k::l, self, m as n, o::*};\n"
                "use crate::p::*;\n"
                "use std::q;\n"
                "use {crate::r, std::s};\n"
                "use crate::t as u;\n"
                "pub(crate) use crate::v::{w::{x, y}};\n"
                "use super::z;\n"
                "use ::{crate::aa, bb};\n"
                "use crate::{self as cc};\n"
                "use crate::w::{x, y as _, z,};\n"
                "fn main() {}\n") ==
        rust({"mod a", "mod b", "crate::h", "crate::i::{j,k::l,self,m,o::*}", "crate::p::*",
              "std::q", "{crate::r,std::s}", "crate::t", "crate::v::{w::{x,y}}", "super::z",
              "::{crate::aa,bb}", "crate::{self}", "crate::w::{x,y,z,}"}));
  CHECK(code_of("src/lib.rs", "use crate::a::{*};\nuse crate::a::{*, b};\n") ==
        rust({"crate::a::{*}", "crate::a::{*,b}"}));
}

TEST_CASE("a use path is built from its names, without spacing, comments or raw prefixes") {
  CHECK(code_of("src/lib.rs",
                "use crate :: a :: b;\n"
                "mod r#async;\n"
                "use crate::r#type::x;\n"
                "use crate::a::{b /* c */, // d\n e};\n"
                "mod rx;\n") ==
        rust({"crate::a::b", "mod async", "crate::type::x", "crate::a::{b,e}", "mod rx"}));
}

TEST_CASE("as and its alias are left out, with any comment between them") {
  CHECK(code_of("src/lib.rs",
                "use crate::a::b as /*d*/ c;\n"
                "use crate::a::{b as // c\n c};\n"
                "use crate::a::{c, b as /*x*/ _};\n") ==
        rust({"crate::a::b", "crate::a::{b}", "crate::a::{c,b}"}));
}

TEST_CASE("a mod inside an inline mod gives no import") {
  CHECK(code_of("src/lib.rs", "mod x {}mod y;\nmod p { mod q { } mod r; }\nmod s;\n") ==
        rust({"mod y", "mod s"}));
}

TEST_CASE("a mod with a path attribute gives no import") {
  CHECK(code_of("src/lib.rs",
                "#[path = \"x.rs\"] mod c;\n"
                "#[cfg(test)]\n#[path = \"y.rs\"]\nmod d;\n"
                "#[path = \"z.rs\"]\n#[cfg(test)]\nmod e;\n"
                "#[path = \"t.rs\"]\n// note\n/* more */\nmod t;\n"
                "#[cfg(test)] mod f;\n"
                "#[path = \"g.rs\"] fn g() {}\n// path\nmod h;\n") == rust({"mod f", "mod h"}));
  CHECK(code_of("src/lib.rs", "#[path = \"p\"]\nfn g() {}\n#[cfg(a)]\nmod c;\nmod d;\n") ==
        rust({"mod c", "mod d"}));
  CHECK(code_of("src/lib.rs", "fn f() {\n    #[path = \"x.rs\"]\n    mod a;\n    mod b;\n}\n") ==
        rust({"mod b"}));
}

TEST_CASE("a rust file with a syntax error keeps the imports outside the error") {
  CHECK(
      code_of("src/lib.rs", "mod a;\nstruct S { mod b; use crate::c; }\nmod d;\nuse crate::e;\n") ==
      rust({"mod a", "crate::c", "mod d", "crate::e"}));
}

TEST_CASE("a rust file that is all one error keeps the imports outside the errors inside it") {
  CHECK(code_of("src/lib.rs", "use crate::a::b;\nmod m;\nfn f() {\n    if x {\n        g();\n") ==
        rust({"crate::a::b", "mod m"}));
}

TEST_CASE("a use path that holds an error gives no import") {
  CHECK(code_of("src/lib.rs", "use crate:a::b;\nuse crate::c;\n") == rust({"crate::c"}));
  CHECK(code_of("src/lib.rs", "use crate::a::{b\nuse crate::c;\nmod d;\n") ==
        rust({"crate::a::{}", "mod d"}));
  CHECK(code_of("src/lib.rs", "use crate::a:_:{c, \nd::e};\n") == rust({}));
  CHECK(code_of("src/lib.rs", "use crate::a::{b, @, e};\nuse crate:x::{y, z};\n") ==
        rust({"crate::a::{b,e}"}));
}

TEST_CASE("a rust file with no imports is still code") {
  CHECK(code_of("src/main.rs", "fn main() {}\n") == rust({}));
  CHECK(code_of("src/main.rs", "") == rust({}));
}

TEST_CASE("names that only end like the rust extension are not parsed") {
  CHECK(code_of("src/xrs", "mod a;\n") == std::nullopt);
  CHECK(code_of("src/x.rs.txt", "mod a;\n") == std::nullopt);
}

TEST_CASE("a rust file whose parse runs out of work counts as having no imports") {
  CHECK(code_of("src/lib.rs", "use a;\n" + times("a?", 24996)) == rust({}));
  CHECK(code_of("src/lib.rs", "use a;\n" + times("r#\"", 6664)) == rust({}));
}

TEST_CASE("a use whose path is missing gives no import") {
  CHECK(code_of("src/lib.rs", "pub use ;\nmod m;\n") == rust({"mod m"}));
}

TEST_CASE("a mod with no semicolon at the end of the file still gives its import") {
  CHECK(code_of("src/lib.rs", "mod m;\nmod n") == rust({"mod m", "mod n"}));
}

TEST_CASE("a /* with no */ after it is not defused in rust") {
  CHECK(code_of("src/lib.rs", "use a;\n/*\nuse b;\n") == rust({"a"}));
}

TEST_CASE("a path attribute reaches its mod across twenty thousand attributes" *
          doctest::timeout(16)) {
  CHECK(code_of("src/lib.rs", "#[path = \"x\"]\n" + times("#[a]\n", 20000) + "mod m;\n") ==
        rust({}));
}

TEST_CASE("an attribute reaches its mod across twenty thousand comment lines" *
          doctest::timeout(4)) {
  CHECK(code_of("src/lib.rs", "#[a]\n" + times("// c\n", 20000) + "mod m;\n") == rust({"mod m"}));
}

TEST_CASE("eight thousand nested mods count as having no imports" * doctest::timeout(3)) {
  CHECK(code_of("src/lib.rs", "use a;\n" + times("mod a {\n", 8000) + times("}\n", 8000)) ==
        rust({}));
}

TEST_CASE("nested mods keep their imports while the query stays within its work") {
  CHECK(code_of("src/lib.rs", "use a;\n" + times("mod a {\n", 120) + times("}\n", 120)) ==
        rust({"a"}));
  CHECK(code_of("src/lib.rs", "use a;\n" + times("mod a {\n", 130) + times("}\n", 130)) ==
        rust({}));
}

TEST_CASE("nested mods in a long rust file keep their imports up to the query's work ceiling") {
  const std::string comment = "//" + std::string(1200000, 'x') + "\n";
  CHECK(code_of("src/lib.rs", "use a;\n" + times("mod a {\n", 2250) + times("}\n", 2250) +
                                  comment) == rust({"a"}));
  CHECK(code_of("src/lib.rs",
                "use a;\n" + times("mod a {\n", 3200) + times("}\n", 3200) + comment) == rust({}));
}

TEST_CASE("a three megabyte rust table stops at the query's work ceiling" * doctest::timeout(60) *
          doctest::test_suite("heavy")) {
  CHECK(code_of("src/lib.rs", "use a;\npub const T: &[u8] = &[" + times("0, ", 1000000) + "];\n") ==
        rust({}));
}

TEST_CASE("a rust file deeper than the query can count counts as having no imports" *
          doctest::timeout(41)) {
  std::vector<std::string> imports{"deep"};
  imports.insert(imports.end(), 32766, "x");
  CHECK(code_of("src/lib.rs", times("fn f() {\n", 32766) + "use deep;\n" +
                                  times("}\nuse x;\n", 32766)) == rust(imports));
  CHECK(code_of("src/lib.rs", times("fn f() {\n", 32767) + "use deep;\n" +
                                  times("}\nuse x;\n", 32767)) == rust({}));
}

TEST_CASE("a long rust file keeps every use") {
  std::string text;
  std::vector<std::string> paths;
  for (int at = 0; at < 1000; ++at) {
    paths.push_back("m" + std::to_string(at));
    text += "use " + paths.back() + ";\n";
  }
  CHECK(code_of("src/lib.rs", text) == rust(paths));
}
}
