#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> cpp(const std::vector<std::string>& imports) {
  return Code{.language = Language::cpp, .imports = imports};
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
                "#include \"\n#include <>\n};\nenum E {\n#include \"e.def\"\n};\n") ==
        cpp({"\"b.inc\"", "<c.def>", "<>", "\"e.def\""}));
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
}
