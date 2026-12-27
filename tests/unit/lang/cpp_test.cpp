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

struct Line {
  std::string text;
  std::vector<std::string> imports;
};

const std::vector<Line> body_lines{
    {"#include \"b.inc\"", {"\"b.inc\""}},
    {"# \tinclude <c.def> \t", {"<c.def>"}},
    {"#pragma \"p\"", {}},
    {"#include M", {}},
    {"#include M\"", {}},
    {"#include \"x.h\" y", {}},
    {"#include x.h>", {}},
    {"#include <x.h> y", {}},
    {"#include \"", {}},
    {"#include <>", {"<>"}},
    {"#include \"q\\\"r.h\"", {"\"q\\\"r.h\""}},
    {"#include \"a.h\"\f", {"\"a.h\""}},
    {"#include \"a.h\"\v// c", {"\"a.h\""}},
    {"#include \"a.h\" \\\n// c", {"\"a.h\""}},
    {"#include \"a.h\" // c \"x\"", {"\"a.h\""}},
    {"#include <c.def>\t//n", {"<c.def>"}},
    {"#include \"d.h\"// e", {"\"d.h\""}},
    {"#include \"x.h\"y", {}},
    {"#include \"x.h\" / y", {}},
    {"#include \"a.h\" /* c */", {"\"a.h\""}},
    {"#include \"a//b.h\" // c", {"\"a//b.h\""}},
    {"#include \"a.h\"//", {"\"a.h\""}},
};
}

TEST_CASE("every c++ include form gives its path with its delimiters, in order") {
  CHECK(languages().code_of("src/a.cpp",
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
  CHECK(languages().code_of("a.hpp", "#include \"a\\\\b.h\"\n#include \"q\\\"r.h\"\n") ==
        cpp({"\"a\\\\b.h\"", "\"q\\\"r.h\""}));
}

TEST_CASE("an include in a struct or enum body gives its trimmed path, and nothing else does") {
  CHECK(languages().code_of(
            "src/a.cpp",
            "struct S {\n#include \"b.inc\"\n# \tinclude <c.def> \t\n#pragma \"p\"\n"
            "#include M\n#include M\"\n#include \"x.h\" y\n#include x.h>\n#include <x.h> y\n"
            "#include \"\n#include <>\n#include \"q\\\"r.h\"\n#include \"a.h\"\f\n};\n"
            "enum E {\n#include \"e.def\"\n};\n") ==
        cpp({"\"b.inc\"", "<c.def>", "<>", "\"q\\\"r.h\"", "\"a.h\"", "\"e.def\""}));
}

TEST_CASE("an include reads the same at top level and in a struct, class, union or enum body") {
  for (const Line& line : body_lines) {
    for (const std::string body :
         {"", "struct S {\n", "class C {\n", "union U {\n", "enum E {\n"}) {
      CAPTURE(line.text);
      CAPTURE(body);
      const std::string end = body.empty() ? "" : "};\n";
      CHECK(languages().code_of("src/a.cpp", body + line.text + "\n" + end) == cpp(line.imports));
    }
  }
}

TEST_CASE("an include in a body gives its path without a line comment after it") {
  CHECK(languages().code_of("src/a.cpp", "struct S {\n#include \"b.inc\" // note\n};\n") ==
        cpp({"\"b.inc\""}));
  CHECK(languages().code_of("src/a.cpp", "struct S {\n#include \"a.h\" // c \"x\"\n};\n") ==
        cpp({"\"a.h\""}));
  CHECK(languages().code_of(
            "src/a.cpp",
            "class C {\n#include <c.def>\t//n\n#include \"d.h\"// e\n#include \"x.h\"y\n"
            "#include \"x.h\" / y\n#include \"b.h\"\n};\n") ==
        cpp({"<c.def>", "\"d.h\"", "\"b.h\""}));
  CHECK(languages().code_of("src/a.cpp", "struct S {\r\n#include \"a.h\"\r\n};\r\n") ==
        cpp({"\"a.h\""}));
}

TEST_CASE("each c++ extension is parsed") {
  for (const std::string path : {"a/m.cpp", "a/m.hpp", "a/m.h", "a/m.cc", "a/m.cxx", "a/m.ipp"}) {
    CAPTURE(path);
    CHECK(languages().code_of(path, "#include \"b.hpp\"\n") == cpp({"\"b.hpp\""}));
  }
}

TEST_CASE("an include in a struct body keeps its place before the includes after it") {
  CHECK(languages().code_of("a/m.cpp", "struct S {\n#include \"a.h\"\n};\n#include \"b.h\"\n") ==
        cpp({"\"a.h\"", "\"b.h\""}));
}

TEST_CASE("an include after an unclosed /* is found") {
  CHECK(languages().code_of("a/m.cpp", "f() /** doc\n#include <b.h>\n") == cpp({"<b.h>"}));
}
}
