#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> cpp(const std::vector<std::string>& imports) {
  return Code{.modules = Modules::include, .imports = imports};
}

std::string times(const std::string& unit, int count) {
  std::string text;
  for (int at = 0; at < count; ++at) {
    text += unit;
  }
  return text;
}
}

TEST_CASE("every c++ include form gives its path with its delimiters, in order") {
  CHECK(code_of("src/a.cpp",
                "#include \"core/base.hpp\"\n"
                "#include <vector>\n"
                "#  include   \"spaced.hpp\"\n"
                "#if FOO\n#include \"y.hpp\"\n#endif\n"
                "#include MACRO_HEADER\n"
                "#include <tree_sitter/api.h>\n"
                "#include \"../x.hpp\"\n"
                "int main() { return 0; }\n") ==
        cpp({"\"core/base.hpp\"", "<vector>", "\"spaced.hpp\"", "\"y.hpp\"", "<tree_sitter/api.h>",
             "\"../x.hpp\""}));
}

TEST_CASE("an include path keeps its delimiters and escapes as written") {
  CHECK(code_of("a.hpp", "#include \"a\\\\b.h\"\n#include \"q\\\"r.h\"\n") ==
        cpp({"\"a\\\\b.h\"", "\"q\\\"r.h\""}));
}

TEST_CASE("an include in a struct or enum body gives its trimmed path, and nothing else does") {
  CHECK(code_of("src/a.cpp",
                "struct S {\n#include \"b.inc\"\n# \tinclude <c.def> \t\n#pragma \"p\"\n"
                "#include M\n#include M\"\n#include \"x.h\" y\n#include x.h>\n#include <x.h> y\n"
                "#include \"\n#include <>\n#include \"q\\\"r.h\"\n#include \"a.h\"\f\n};\n"
                "enum E {\n#include \"e.def\"\n};\n") ==
        cpp({"\"b.inc\"", "<c.def>", "<>", "\"q\\\"r.h\"", "\"a.h\"", "\"e.def\""}));
}

TEST_CASE("an include in a body reads as the same line does at top level") {
  for (const std::string line : {"#include \"b.inc\"",
                                 "# \tinclude <c.def> \t",
                                 "#pragma \"p\"",
                                 "#include M",
                                 "#include M\"",
                                 "#include \"x.h\" y",
                                 "#include x.h>",
                                 "#include <x.h> y",
                                 "#include \"",
                                 "#include <>",
                                 "#include \"q\\\"r.h\"",
                                 "#include \"a.h\"\f",
                                 "#include \"a.h\"\v// c",
                                 "#include \"a.h\" \\\n// c",
                                 "#include \"a.h\" // c \"x\"",
                                 "#include <c.def>\t//n",
                                 "#include \"d.h\"// e",
                                 "#include \"x.h\"y",
                                 "#include \"x.h\" / y",
                                 "#include \"a.h\" /* c */",
                                 "#include \"a//b.h\" // c",
                                 "#include \"a.h\"//"}) {
    for (const std::string body : {"struct S {\n", "class C {\n", "union U {\n", "enum E {\n"}) {
      CAPTURE(line);
      CAPTURE(body);
      CHECK(code_of("src/a.cpp", body + line + "\n};\n") == code_of("src/a.cpp", line + "\n"));
    }
  }
}

TEST_CASE("an include in a body gives its path without a line comment after it") {
  CHECK(code_of("src/a.cpp", "struct S {\n#include \"b.inc\" // note\n};\n") == cpp({"\"b.inc\""}));
  CHECK(code_of("src/a.cpp", "struct S {\n#include \"a.h\" // c \"x\"\n};\n") == cpp({"\"a.h\""}));
  CHECK(code_of("src/a.cpp",
                "class C {\n#include <c.def>\t//n\n#include \"d.h\"// e\n#include \"x.h\"y\n"
                "#include \"x.h\" / y\n#include \"b.h\"\n};\n") ==
        cpp({"<c.def>", "\"d.h\"", "\"b.h\""}));
  CHECK(code_of("src/a.cpp", "struct S {\r\n#include \"a.h\"\r\n};\r\n") == cpp({"\"a.h\""}));
}

TEST_CASE("each c++ extension is parsed") {
  for (const std::string path : {"a/m.cpp", "a/m.hpp", "a/m.h", "a/m.cc", "a/m.cxx", "a/m.ipp"}) {
    CAPTURE(path);
    CHECK(code_of(path, "#include \"b.hpp\"\n") == cpp({"\"b.hpp\""}));
  }
}

TEST_CASE("a c++ file with a syntax error keeps the includes outside the error") {
  CHECK(code_of("a.cpp",
                "#include \"a.hpp\"\nint f( {\n#include \"in.hpp\"\n}\n#include \"out.hpp\"\n") ==
        cpp({"\"a.hpp\"", "\"out.hpp\""}));
}

TEST_CASE("a c++ file that is all one error keeps the includes outside the errors inside it") {
  CHECK(code_of("a/m.cpp",
                "#include \"a.hpp\"\nint f() {\n  if (x) {\n  if (x) {\n  if (x) {\n  if (x) {\n"
                "    g();\n") == cpp({"\"a.hpp\""}));
}

TEST_CASE("an include path that holds an error gives no import") {
  CHECK(code_of("a/m.cpp", "#include \"a.hp\np\"\n#include \"b.hpp\"\n") == cpp({"\"b.hpp\""}));
}

TEST_CASE("an include in a struct body keeps its place before the includes after it") {
  CHECK(code_of("a/m.cpp", "struct S {\n#include \"a.h\"\n};\n#include \"b.h\"\n") ==
        cpp({"\"a.h\"", "\"b.h\""}));
}

TEST_CASE("an include after an unclosed /* is found") {
  CHECK(code_of("a/m.cpp", "f() /** doc\n#include <b.h>\n") == cpp({"<b.h>"}));
}

TEST_CASE("a c++ file with no includes is still code") {
  CHECK(code_of("a.cpp", "int x = 1;\n") == cpp({}));
}

TEST_CASE("names that only end like a c++ extension are not parsed") {
  for (const std::string path :
       {"a/xcpp", "a/xhpp", "a/xh", "a/xcc", "a/xcxx", "a/xipp", "a/x.c"}) {
    CAPTURE(path);
    CHECK(code_of(path, "#include \"b.hpp\"\n") == std::nullopt);
  }
}

TEST_CASE("a c++ file whose parse runs out of work counts as having no imports") {
  CHECK(code_of("src/a.cpp", "#include \"a.h\"\n" + times("f<a>(", 25000)) == cpp({}));
  CHECK(code_of("src/a.cpp", "#include \"a.h\"\n" + times("a<", 24992)) == cpp({}));
}

TEST_CASE("a long c++ file keeps every include") {
  std::string text;
  std::vector<std::string> paths;
  for (int at = 0; at < 1000; ++at) {
    paths.push_back("\"m" + std::to_string(at) + ".h\"");
    text += "#include " + paths.back() + "\n";
  }
  CHECK(code_of("src/a.cpp", text) == cpp(paths));
}
}
