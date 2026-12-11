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
                "fn main() {}\n") ==
        rust({"mod a", "mod b", "crate::h", "crate::i::j", "crate::i::k::l", "crate::i",
              "crate::i::m", "crate::i::o", "crate::p", "crate::r", "crate::t", "crate::v::w::x",
              "crate::v::w::y", "crate::aa"}));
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
}

TEST_CASE("a rust file with a syntax error keeps the imports outside the error") {
  CHECK(
      code_of("src/lib.rs", "mod a;\nstruct S { mod b; use crate::c; }\nmod d;\nuse crate::e;\n") ==
      rust({"mod a", "crate::c", "mod d", "crate::e"}));
}

TEST_CASE("a rust file with no imports is still code") {
  CHECK(code_of("src/main.rs", "fn main() {}\n") == rust({}));
  CHECK(code_of("src/main.rs", "") == rust({}));
}

TEST_CASE("names that only end like the rust extension are not parsed") {
  CHECK(code_of("src/xrs", "mod a;\n") == std::nullopt);
  CHECK(code_of("src/x.rs.txt", "mod a;\n") == std::nullopt);
}
}
