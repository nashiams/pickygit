#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "lang/lang.hpp"

namespace pickygit {
namespace {
std::optional<Code> go(const std::vector<std::string>& imports) {
  return Code{.modules = Modules::folder, .imports = imports};
}

std::string times(const std::string& unit, int count) {
  std::string text;
  for (int at = 0; at < count; ++at) {
    text += unit;
  }
  return text;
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

TEST_CASE("an import after an unclosed /* is found") {
  CHECK(code_of("cmd/main.go", "package main\ntype T struct { /*\nimport \"a\"\n") == go({"a"}));
}

TEST_CASE("a go file with no imports is still code") {
  CHECK(code_of("cmd/main.go", "package main\n") == go({}));
  CHECK(code_of("cmd/main.go", "") == go({}));
}

TEST_CASE("names that only end like the go extension are not parsed") {
  CHECK(code_of("cmd/xgo", "package main\nimport \"a\"\n") == std::nullopt);
  CHECK(code_of("cmd/x.go.txt", "package main\nimport \"a\"\n") == std::nullopt);
}

TEST_CASE("a go file whose parse runs out of work counts as having no imports") {
  CHECK(code_of("cmd/main.go", "package main\nimport \"a\"\n" + times("[]{", 25000)) == go({}));
}

TEST_CASE("a long go file keeps every import") {
  std::string text = "package main\n";
  std::vector<std::string> paths;
  for (int at = 0; at < 1000; ++at) {
    paths.push_back("m" + std::to_string(at));
    text += "import \"" + paths.back() + "\"\n";
  }
  CHECK(code_of("cmd/main.go", text) == go(paths));
}
}
