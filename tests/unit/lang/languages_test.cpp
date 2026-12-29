#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "changes.hpp"
#include "lang/lang.hpp"

namespace pickygit {
namespace {
struct Read {
  Modules modules{};
  std::string path;
  std::string text;
  std::vector<std::string> imports;
};

struct Unparsed {
  std::string text;
  std::vector<std::string> paths;
};

struct Lines {
  Modules modules{};
  std::string path;
  std::string head;
  std::string before;
  std::string after;
  std::string quote;
  std::string close;
};

struct Budget {
  Modules modules{};
  std::string path;
  std::string head;
  std::string unit;
  int count{};
  std::string comment;
  std::size_t room{};
  std::string import;
};

const std::vector<Read> syntax_errors{
    {Modules::crate, "src/lib.rs", "if x {\n) mod z;\n", {}},
    {Modules::include,
     "a.cpp",
     "#include \"a.hpp\"\nint f( {\n#include \"in.hpp\"\n}\n#include \"out.hpp\"\n",
     {"\"a.hpp\"", "\"out.hpp\""}},
    {Modules::folder,
     "cmd/main.go",
     "package main\nimport \"a\"\nfunc f( {\nimport \"b\"\n}\nimport \"c\"\n",
     {"a", "b", "c"}},
    {Modules::dotted, "p/q.py", "import a\nf(( g(1)\nimport b\n", {"a"}},
    {Modules::dotted, "p/q.py", "import a\n)))\nfrom . import b\n", {"a", ".b"}},
    {Modules::crate,
     "src/lib.rs",
     "mod a;\nstruct S { mod b; use crate::c; }\nmod d;\nuse crate::e;\n",
     {"mod a", "crate::c", "mod d", "crate::e"}},
    {Modules::script,
     "x.ts",
     "import a from \"./a\";\nfunction f( { g(require(\"./b\")); }\n",
     {"./a"}},
    {Modules::script,
     "x.ts",
     "import a from \"./a\";\n)))\nimport z from \"./z\";\n",
     {"./a", "./z"}},
};

const std::vector<Read> whole_errors{
    {Modules::include,
     "a/m.cpp",
     "#include \"a.hpp\"\nint f() {\n  if (x) {\n  if (x) {\n  if (x) {\n  if (x) {\n"
     "    g();\n",
     {"\"a.hpp\""}},
    {Modules::folder,
     "cmd/main.go",
     "package main\nimport \"a/b\"\nfunc f() {\n\tif x {\n\tif x {\n\tif x {\n\tif x {\n"
     "\tif x {\n\t\tg()\n",
     {"a/b"}},
    {Modules::dotted,
     "p/q.py",
     "import a\nfrom .b import c\nx = f(\n  g(\n  g(\n  g(\n  g(\n  g(\n  g(\n  1\n",
     {"a", ".b"}},
    {Modules::crate,
     "src/lib.rs",
     "use crate::a::b;\nmod m;\nfn f() {\n    if x {\n        g();\n",
     {"crate::a::b", "mod m"}},
    {Modules::script,
     "a/m.ts",
     "import a from \"./a\";\nfunction f() {\n  if (x) {\n  if (x) {\n  if (x) {\n"
     "    g();\n",
     {"./a"}},
    {Modules::script,
     "a/m.tsx",
     "import a from \"./a\";\nconst X = () => (\n<div>\n<div>\n<div>\n<div>\n<div>\n"
     "<div>\n<div>\n<div>\n<div>\ntext\n",
     {"./a"}},
};

const std::vector<Read> broken_paths{
    {Modules::include, "a/m.cpp", "#include \"a.hp\np\"\n#include \"b.hpp\"\n", {"\"b.hpp\""}},
    {Modules::folder,
     "m/x.go",
     "package m\nimport (\n\t\"fmt\n\t\"os\"\n\t\"strings\"\n)\n",
     {"strings"}},
    {Modules::folder, "m/x.go", "package main\nimport \"abc\nimport \"d\"\nimport \"e\"\n", {"e"}},
    {Modules::dotted, "p/q.py", "from .models im\nfrom .views import x\n", {}},
    {Modules::dotted, "p/q.py", "import a, b.\nimport c\n", {"a"}},
    {Modules::dotted, "p/q.py", "from a..b import c\nimport d\n", {"d"}},
    {Modules::crate, "src/lib.rs", "use crate:a::b;\nuse crate::c;\n", {"crate::c"}},
    {Modules::crate,
     "src/lib.rs",
     "use crate::a::{b\nuse crate::c;\nmod d;\n",
     {"crate::a::{}", "mod d"}},
    {Modules::crate, "src/lib.rs", "use crate::a:_:{c, \nd::e};\n", {}},
    {Modules::crate,
     "src/lib.rs",
     "use crate::a::{b, @, e};\nuse crate:x::{y, z};\n",
     {"crate::a::{b,e}"}},
    {Modules::script, "a/m.ts", "import a from \"./x\n/y\";\nimport b from \"./b\";\n", {"./b"}},
};

const std::vector<Read> no_imports{
    {Modules::include, "a.cpp", "int x = 1;\n", {}},
    {Modules::include, "a.cpp", "", {}},
    {Modules::folder, "cmd/main.go", "package main\nfunc main() {}\n", {}},
    {Modules::folder, "cmd/main.go", "", {}},
    {Modules::dotted, "p/q.py", "x = 1\n", {}},
    {Modules::dotted, "p/q.py", "", {}},
    {Modules::crate, "src/main.rs", "fn main() {}\n", {}},
    {Modules::crate, "src/main.rs", "", {}},
    {Modules::script, "x.ts", "export const x = 1;\n", {}},
    {Modules::script, "x.ts", "", {}},
};

const std::vector<Unparsed> unparsed{
    {"#include \"b.hpp\"\n", {"a/xcpp", "a/xhpp", "a/xh", "a/xcc", "a/xcxx", "a/xipp", "a/x.c"}},
    {"package main\nimport \"a\"\n", {"cmd/xgo", "cmd/x.go.txt"}},
    {"import a\n", {"p/xpy", "p/x.pyc"}},
    {"mod a;\n", {"src/xrs", "src/x.rs.txt"}},
    {"import a from \"./a\";\n",
     {"notes.txt", "a/x.md", "a/x.json", "a/xts", "a/xmts", "a/xcts", "a/xjs", "a/xmjs", "a/xcjs",
      "a/xtsx", "a/xjsx", "a/x.ts.txt"}},
};

const std::vector<Lines> long_files{
    {Modules::include, "src/a.cpp", "", "#include \"", ".h\"\n", "\"", ".h\""},
    {Modules::folder, "cmd/main.go", "package main\n", "import \"", "\"\n", "", ""},
    {Modules::dotted, "p/q.py", "", "import ", "\n", "", ""},
    {Modules::crate, "src/lib.rs", "", "use ", ";\n", "", ""},
    {Modules::script, "src/a.ts", "", "import \"", "\";\n", "", ""},
};

const std::vector<Budget> budgets{
    {Modules::include, "src/a.cpp", "#include \"z.h\"\n", "f<a>(", 20, "//", 137, "\"z.h\""},
    {Modules::include, "src/a.cpp", "#include \"z.h\"\n", "a<", 30, "//", 515, "\"z.h\""},
    {Modules::folder, "cmd/main.go", "package main\nimport \"z\"\n", "[]{", 30, "//", 26, "z"},
    {Modules::dotted, "p/q.py", "import z\n", "[]{", 20, "#", 151, "z"},
    {Modules::crate, "src/lib.rs", "mod z;\n", "a?", 40, "//", 513, "mod z"},
    {Modules::crate, "src/lib.rs", "mod z;\n", "r#\"", 40, "//", 93, "mod z"},
    {Modules::script, "src/a.ts", "import \"./z\";\n", "[]{", 30, "//", 313, "./z"},
    {Modules::script, "src/a.ts", "import \"./z\";\n", "x = a < b > (", 30, "//", 56, "./z"},
    {Modules::script, "src/a.ts", "import \"./z\";\n", "r#\"", 151, "//", 4, "./z"},
};

std::optional<Code> wanted(const Read& row) {
  return Code{.modules = row.modules, .imports = row.imports};
}
}

TEST_CASE("a file with a syntax error keeps the imports outside the error") {
  for (const Read& row : syntax_errors) {
    CAPTURE(row.path);
    CAPTURE(row.text);
    CHECK(languages().code_of(row.path, row.text) == wanted(row));
  }
}

TEST_CASE("a file that is all one error keeps the imports outside the errors inside it") {
  for (const Read& row : whole_errors) {
    CAPTURE(row.path);
    CAPTURE(row.text);
    CHECK(languages().code_of(row.path, row.text) == wanted(row));
  }
}

TEST_CASE("an import path that holds an error gives no import") {
  for (const Read& row : broken_paths) {
    CAPTURE(row.path);
    CAPTURE(row.text);
    CHECK(languages().code_of(row.path, row.text) == wanted(row));
  }
}

TEST_CASE("a file with no imports is still code") {
  for (const Read& row : no_imports) {
    CAPTURE(row.path);
    CAPTURE(row.text);
    CHECK(languages().code_of(row.path, row.text) == wanted(row));
  }
}

TEST_CASE("names that only end like a language's extension are not parsed") {
  for (const Unparsed& row : unparsed) {
    for (const std::string& path : row.paths) {
      CAPTURE(path);
      CHECK(languages().code_of(path, row.text) == std::nullopt);
    }
  }
}

TEST_CASE("a long file keeps every import") {
  for (const Lines& row : long_files) {
    std::string text = row.head;
    std::vector<std::string> imports;
    for (int at = 0; at < 1000; ++at) {
      const std::string name = "m" + std::to_string(at);
      text += row.before + name + row.after;
      imports.push_back(row.quote + name + row.close);
    }
    CAPTURE(row.path);
    CHECK(languages().code_of(row.path, text) ==
          std::optional(Code{.modules = row.modules, .imports = imports}));
  }
}

TEST_CASE("imports are kept with just room for the parse's work, and one byte less drops them") {
  for (const Budget& row : budgets) {
    const std::string text = row.head + times(row.unit, row.count) + "\n" + row.comment;
    CAPTURE(row.path);
    CAPTURE(row.unit);
    CHECK(languages().code_of(row.path, text + std::string(row.room, 'x') + "\n") ==
          std::optional(Code{.modules = row.modules, .imports = {row.import}}));
    CHECK(languages().code_of(row.path, text + std::string(row.room - 1, 'x') + "\n") ==
          std::optional(Code{.modules = row.modules, .imports = {}}));
  }
}

TEST_CASE("go imports above code that is too much work to parse are found") {
  const std::optional<Code> z = Code{.modules = Modules::folder, .imports = {"z"}};
  for (const std::string head : {"func x() {}\n", "type x y\n", "var x y\n", "const x = 1\n"}) {
    const std::string text = "package main\nimport \"z\"\n" + head + times("[]{", 300);
    CHECK(languages().code_of("cmd/main.go", text) == z);
  }
}
}
