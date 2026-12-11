#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> go(const std::vector<std::string>& imports) {
  return Code{.language = Language::go, .imports = imports};
}
}

TEST_CASE("every go import form gives its path, in order") {
  CHECK(code_of("cmd/main.go",
                "package main\n"
                "import \"a/b\"\n"
                "import (\n"
                "\tc \"c/d\"\n"
                "\t_ \"e\"\n"
                "\t. \"f\"\n"
                "\t`g/h`\n"
                "\t\"i\\x41\"\n"
                ")\n"
                "import j `k`\n"
                "func main() {}\n") == go({"a/b", "c/d", "e", "f", "g/h", "i\\x41", "k"}));
}

TEST_CASE("a go file with a syntax error keeps the imports outside the error") {
  CHECK(code_of("cmd/main.go",
                "package main\nimport \"a\"\nfunc f( {\nimport \"b\"\n}\nimport \"c\"\n") ==
        go({"a", "b", "c"}));
}

TEST_CASE("a go file that is all one error keeps the imports outside the errors inside it") {
  CHECK(code_of("cmd/main.go",
                "package main\nimport \"a/b\"\nfunc f() {\n\tif x {\n\tif x {\n\tif x {\n\tif x {\n"
                "\tif x {\n\t\tg()\n") == go({"a/b"}));
}

TEST_CASE("an import path that holds an error gives no import") {
  CHECK(code_of("m/x.go", "package m\nimport (\n\t\"fmt\n\t\"os\"\n\t\"strings\"\n)\n") ==
        go({"strings"}));
  CHECK(code_of("m/x.go", "package main\nimport \"abc\nimport \"d\"\nimport \"e\"\n") == go({"e"}));
}

TEST_CASE("a go file with no imports is still code") {
  CHECK(code_of("cmd/main.go", "package main\n") == go({}));
  CHECK(code_of("cmd/main.go", "") == go({}));
}

TEST_CASE("names that only end like the go extension are not parsed") {
  CHECK(code_of("cmd/xgo", "package main\nimport \"a\"\n") == std::nullopt);
  CHECK(code_of("cmd/x.go.txt", "package main\nimport \"a\"\n") == std::nullopt);
}
}
