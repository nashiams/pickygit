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
}

TEST_CASE("every go import form gives its path, in order") {
  CHECK(languages().code_of("cmd/main.go",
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
                            "func main() {}\n") ==
        go({"a/b", "c/d", "e", "f", "g/h", "i\\x41", "k"}));
}

TEST_CASE("an import after an unclosed /* is found") {
  CHECK(languages().code_of("cmd/main.go", "package main\ntype T struct { /*\nimport \"a\"\n") ==
        go({"a"}));
}

TEST_CASE("every import is found whatever stands around it") {
  for (const std::string text :
       {"package main\nimport (\n\t\"a\"\n/*\nfunc f\n*/\n\t\"b\"\n)\n",
        "package main\nimport (\n\t\"a\"\n\t\"b\"\n)\n/*\nfunc f\n*/\nfunc main() {}\n",
        "package main\nimport (\n\t\"a\"\n\t\"b\"\n)\nfunc main( {\n\tif {\ntype T struct\n",
        "package main\r\nimport \"a\"\r\nvar x = 1\r\nimport \"b\"\r\nfunc main() {}\r\n"}) {
    CAPTURE(text);
    CHECK(languages().code_of("cmd/main.go", text) == go({"a", "b"}));
  }
}
}
