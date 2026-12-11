#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> typescript(const std::vector<std::string>& imports) {
  return Code{.language = Language::typescript, .imports = imports};
}

const std::string forms = R"ts(import a from "./a";
import { b } from '../b';
import * as c from "c/pkg";
import type { D } from "./d";
import { type L } from "./l";
import "./side-effect";
import e = require("./e");
export { f } from "./f";
export * from "./g";
export type { H } from "./h";
const i = require("./i");
const j = await import("./j");
import n from "..";
)ts";

const std::vector<std::string> specifiers{"./a",           "../b", "c/pkg", "./d", "./l",
                                          "./side-effect", "./e",  "./f",   "./g", "./h",
                                          "./i",           "./j",  ".."};
}

TEST_CASE("every typescript import form gives its specifier, in order") {
  CHECK(code_of("src/x.ts", forms) == typescript(specifiers));
  CHECK(code_of("src/x.tsx", forms) == typescript(specifiers));
}

TEST_CASE("the specifier is the text between the quotes, as written") {
  CHECK(code_of("x.ts", "import e from \"./a\\x2fb\";\nimport \"\";\n") ==
        typescript({"./a\\x2fb", ""}));
}

TEST_CASE("a require or import call needs a string literal as its first argument") {
  CHECK(code_of("x.ts",
                "const k = require(`./k`);\nconst m = require(\"./m\" + s);\n"
                "x.require(\"./q\");\nrequire(\"./r\", 2);\nconst v = load(\"./v\");\n") ==
        typescript({"./r"}));
}

TEST_CASE("each typescript and javascript extension is parsed") {
  for (const std::string path :
       {"a/x.ts", "a/x.mts", "a/x.cts", "a/x.js", "a/x.mjs", "a/x.cjs", "a/x.tsx", "a/x.jsx"}) {
    CAPTURE(path);
    CHECK(code_of(path, "import a from \"./a\";\n") == typescript({"./a"}));
  }
}

TEST_CASE("jsx and javascript files use the tsx grammar, and ts files keep type assertions") {
  const std::string jsx =
      "import a from \"./a\";\n"
      "export default function X() { return <div>{require(\"./b\")}</div>; }\n"
      "import c from \"./c\";\n";
  for (const std::string path : {"x.tsx", "x.jsx", "x.js", "x.mjs", "x.cjs"}) {
    CAPTURE(path);
    CHECK(code_of(path, jsx) == typescript({"./a", "./b", "./c"}));
  }
  for (const std::string path : {"x.ts", "x.mts", "x.cts"}) {
    CAPTURE(path);
    CHECK(code_of(path, "const v = <T>w;\nimport q from \"./q\";\n") == typescript({"./q"}));
  }
}

TEST_CASE("a file with a syntax error keeps the imports outside the error") {
  CHECK(code_of("x.ts", "import a from \"./a\";\nfunction f( { g(require(\"./b\")); }\n") ==
        typescript({"./a"}));
  CHECK(code_of("x.ts", "import a from \"./a\";\n)))\nimport z from \"./z\";\n") ==
        typescript({"./a", "./z"}));
}

TEST_CASE("a typescript file with no imports is still code") {
  CHECK(code_of("x.ts", "export const x = 1;\n") == typescript({}));
  CHECK(code_of("x.ts", "") == typescript({}));
}

TEST_CASE("no grammar parses other files") {
  for (const std::string path : {"notes.txt", "a/x.json", "a/xts", "a/xmts", "a/xcts", "a/xjs",
                                 "a/xmjs", "a/xcjs", "a/xtsx", "a/xjsx", "a/x.ts.txt"}) {
    CAPTURE(path);
    CHECK(code_of(path, "import a from \"./a\";\n") == std::nullopt);
  }
}
}
