#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> typescript(const std::vector<std::string>& imports) {
  return Code{.modules = Modules::script, .imports = imports};
}

std::string times(const std::string& unit, int count) {
  std::string text;
  for (int at = 0; at < count; ++at) {
    text += unit;
  }
  return text;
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

TEST_CASE("only a call to require or import itself gives an import") {
  CHECK(code_of("a/m.ts",
                "importScripts(\"./w\");\nrequirejs(\"./r\");\nx.import(\"./i\");\n"
                "import_it(\"./j\");\n") == typescript({}));
}

TEST_CASE("each typescript and javascript extension is parsed") {
  for (const std::string path :
       {"a/m.ts", "a/m.mts", "a/m.cts", "a/m.js", "a/m.mjs", "a/m.cjs", "a/m.tsx", "a/m.jsx"}) {
    CAPTURE(path);
    CHECK(code_of(path, "import a from \"./a\";\n") == typescript({"./a"}));
  }
}

TEST_CASE("jsx and javascript files use the tsx grammar, and ts files keep type assertions") {
  const std::string jsx =
      "import a from \"./a\";\n"
      "export default function X() { return <div>{require(\"./b\")}</div>; }\n"
      "import c from \"./c\";\n";
  for (const std::string path : {"m.tsx", "m.jsx", "m.js", "m.mjs", "m.cjs"}) {
    CAPTURE(path);
    CHECK(code_of(path, jsx) == typescript({"./a", "./b", "./c"}));
  }
  for (const std::string path : {"m.ts", "m.mts", "m.cts"}) {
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

TEST_CASE("a file that is all one error keeps the imports outside the errors inside it") {
  CHECK(code_of("a/m.ts",
                "import a from \"./a\";\nfunction f() {\n  if (x) {\n  if (x) {\n  if (x) {\n"
                "    g();\n") == typescript({"./a"}));
  CHECK(code_of("a/m.tsx",
                "import a from \"./a\";\nconst X = () => (\n<div>\n<div>\n<div>\n<div>\n<div>\n"
                "<div>\n<div>\n<div>\n<div>\ntext\n") == typescript({"./a"}));
}

TEST_CASE("a string that holds an error gives no import") {
  CHECK(code_of("a/m.ts", "import a from \"./x\n/y\";\nimport b from \"./b\";\n") ==
        typescript({"./b"}));
}

TEST_CASE("a /* that starts no comment keeps the imports after it with no */ in the file") {
  const std::string rest = " const c = require(\"./c\");\nimport d from \"./d\";\n";
  CHECK(code_of("a/m.tsx", "const a = <a b=\" /* x\" />;" + rest) == typescript({"./c", "./d"}));
  CHECK(code_of("a/m.jsx", "const a = <a b=' /* x' />;" + rest) == typescript({"./c", "./d"}));
  CHECK(code_of("a/m.ts", "y = /re/*a;" + rest) == typescript({"./c", "./d"}));
  CHECK(code_of("a/m.ts", "x = /*a/b;" + rest) == typescript({"./c", "./d"}));
  CHECK(code_of("a/m.ts", "function f() { return /*a/b; }" + rest) == typescript({"./c", "./d"}));
  CHECK(code_of("a/m.ts", "function f() { return /*a\u2028/b; }" + rest) ==
        typescript({"./c", "./d"}));
  CHECK(code_of("a/m.ts", "function* g() { yield /*a/b; }" + rest) == typescript({"./c", "./d"}));
  CHECK(code_of("a/m.ts", "function* g() { f(yield /*a/b); }" + rest) ==
        typescript({"./c", "./d"}));
}

TEST_CASE("a file of route strings with no */ keeps its imports") {
  CHECK(code_of("src/app.ts",
                "import { Hono } from \"hono\"\nconst app = new Hono()\napp.get(\"/*\", page)\n"
                "app.use(\"/api/*\", auth)\nexport * from \"./routes\"\n") ==
        typescript({"hono", "./routes"}));
}

TEST_CASE("an import after an unclosed /* is found") {
  CHECK(code_of("a/m.ts", "class A { /*\nimport a from \"./a\";\n") == typescript({"./a"}));
  CHECK(code_of("a/m.ts", "class A { /* a *//* c\nconst c = require(\"./c\");\n") ==
        typescript({"./c"}));
}

TEST_CASE("an import after an unclosed /* is found in javascript and tsx too") {
  for (const std::string path : {"a/m.js", "a/m.tsx", "a/m.mts"}) {
    CAPTURE(path);
    CHECK(code_of(path, "class A { /*\nimport a from \"./a\";\n") == typescript({"./a"}));
  }
}

TEST_CASE("a * right after the last */ is code, not the start of a comment") {
  CHECK(code_of("a/m.ts", "type T = /* a */*\nimport a from \"./a\";\n") == typescript({"./a"}));
}

TEST_CASE("comments before the argument of import() or require() are skipped") {
  CHECK(code_of("a/m.ts", "const m = import(/* webpackChunkName: \"m\" */ \"./m\");\n") ==
        typescript({"./m"}));
  CHECK(code_of("a/m.js", "const c = require(\n  // the config\n  \"./config\"\n);\n") ==
        typescript({"./config"}));
  CHECK(code_of("a/m.tsx", "const P = lazy(() => import(/* @vite-ignore */ \"./Page\"));\n") ==
        typescript({"./Page"}));
}

TEST_CASE("export import x = require(...) gives its specifier though the grammar splits it") {
  CHECK(code_of("a/m.ts", "export import fs = require(\"./fs\");\nimport b from \"./after\";\n") ==
        typescript({"./fs", "./after"}));
  CHECK(code_of("a/m.ts", "export import g = require(/* x */ \"./g\")") == typescript({"./g"}));
  CHECK(code_of("a/m.ts",
                "export import a = require;\n(\"./x\");\nexport import c = b(\"./y\");\n") ==
        typescript({}));
  CHECK(code_of("a/m.ts", "export type A = require\n(\"./a\");\n") == typescript({}));
}

TEST_CASE("export import require = x(...) gives an import only when x is require") {
  CHECK(code_of("a/m.ts", "export import require = b\n(\"./y\");") == typescript({}));
  CHECK(code_of("a/m.ts", "export import require = require\n(\"./z\");") == typescript({"./z"}));
}

TEST_CASE("twenty thousand split requires before one argument give one import" *
          doctest::timeout(11)) {
  CHECK(code_of("a/m.ts", times("export import x = require\n", 20000) + "(\"./b\");") ==
        typescript({"./b"}));
}

TEST_CASE("twenty thousand statements in two thousand nested exports give no import" *
          doctest::timeout(5)) {
  CHECK(code_of("a/m.js", "import a from './a';\n" + times("export default () => {\n", 2000) +
                              times("x;\n", 20000) + times("};\n", 2000)) == typescript({}));
}

TEST_CASE("a file that starts with an expression statement keeps its imports") {
  CHECK(code_of("a/m.js", "\"use strict\";\nimport a from \"./a\";\n") == typescript({"./a"}));
}

TEST_CASE("export import x = require(...) gives its specifier with comments or a line break") {
  for (const std::string spelled :
       {"export import x = /*c*/ require(\"./b\");", "export import x = // c\n require(\"./b\");",
        "export import x /*c*/ = require(\"./b\");", "export import /*c*/ x = require(\"./b\");",
        "export import x = require\n(\"./b\");", "export import x = require // c\n(\"./b\");"}) {
    CAPTURE(spelled);
    CHECK(code_of("a/m.ts", spelled) == typescript({"./b"}));
  }
}

TEST_CASE("a line comment that ends in a lone cr, u+2028 or u+2029 ends its line") {
  for (const std::string end : {"\r", "\u2028", "\u2029"}) {
    CAPTURE(end);
    CHECK(code_of("a/m.ts", "x = 1\n// c" + end + "import \"./s\"\n") == typescript({"./s"}));
    CHECK(code_of("a/m.js", "const r = require(\"./r\")\n// c" + end +
                                "export { b } from \"./e\"\n") == typescript({"./r", "./e"}));
  }
}

TEST_CASE("a typescript file with no imports is still code") {
  CHECK(code_of("x.ts", "export const x = 1;\n") == typescript({}));
  CHECK(code_of("x.ts", "") == typescript({}));
}

TEST_CASE("no grammar parses other files") {
  for (const std::string path : {"notes.txt", "a/x.md", "a/x.json", "a/xts", "a/xmts", "a/xcts",
                                 "a/xjs", "a/xmjs", "a/xcjs", "a/xtsx", "a/xjsx", "a/x.ts.txt"}) {
    CAPTURE(path);
    CHECK(code_of(path, "import a from \"./a\";\n") == std::nullopt);
  }
}

TEST_CASE("a typescript file whose parse runs out of work counts as having no imports") {
  CHECK(code_of("src/a.ts", "import \"a\";\n" + times("r#\"", 129)) == typescript({}));
  CHECK(code_of("src/a.ts", "import \"a\";\n" + times("x = a < b > (", 383)) == typescript({}));
  CHECK(code_of("src/a.ts", "import \"a\";\n" + times("[]{", 16662)) == typescript({}));
}

TEST_CASE("a dense typescript file inside its parse's work keeps its imports") {
  CHECK(code_of("src/a.ts", "import \"a\";\n" + times("r#\"", 47)) == typescript({"a"}));
  CHECK(code_of("src/a.ts", "import \"a\";\n" + times("#if X\n", 1664)) == typescript({"a"}));
}

TEST_CASE("a long typescript file keeps every import") {
  std::string text;
  std::vector<std::string> paths;
  for (int at = 0; at < 1000; ++at) {
    paths.push_back("m" + std::to_string(at));
    text += "import \"" + paths.back() + "\";\n";
  }
  CHECK(code_of("src/a.ts", text) == typescript(paths));
}
}
