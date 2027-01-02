#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/names/written.hpp"

namespace pickygit {
TEST_CASE("a file waits for the file whose new word it uses, in any language") {
  CHECK(waits_in({rewritten("src/amain.zig", "const ledger = @import(\"zledger.zig\");\n",
                            "const ledger = @import(\"zledger.zig\");\nledger.postEntry(1);\n"),
                  rewritten("src/zledger.zig", "pub fn open() void {}\n",
                            "pub fn open() void {}\npub fn postEntry(n: u8) void {}\n")}) ==
        Shown{"src/amain.zig > src/zledger.zig"});
  CHECK(waits_in({rewritten("A.java", "class A {}\n", "class A { int n = Money.cents(1); }\n"),
                  rewritten("Money.java", "class Money {}\n",
                            "class Money { static int cents(int n) { return n; } }\n")}) ==
        Shown{"A.java > Money.java"});
}

TEST_CASE("a file that loses a word waits for the files that stop using it") {
  CHECK(waits_in({rewritten("lib/text.rb", "def trim(line)\nend\ndef pad(line)\nend\n",
                            "def pad(line)\nend\n"),
                  rewritten("main.rb", "require 'lib/text'\nputs trim(line)\n",
                            "require 'lib/text'\nputs line\n")}) == Shown{"lib/text.rb > main.rb"});
}

TEST_CASE("a file that loses a word waits for the file that stops naming it too") {
  const std::string before = "function render() {}\n";
  const std::string after = "function other() {}\n";
  CHECK(waits_in({rewritten("main.js", "// util\nrender()\n", "stay()\n"),
                  rewritten("util.js", before, after)}) == Shown{"util.js > main.js"});
  CHECK(waits_in({rewritten("main.js", "from 'old-part'\nrender()\n", "stay()\n"),
                  rewritten("old-part.js", before, after)}) == Shown{"old-part.js > main.js"});
}

TEST_CASE("a file waits only for what it both names and uses itself") {
  CHECK(waits_in({rewritten("a.js", "", "util\nrender()\n"), rewritten("b.js", "", "render()\n"),
                  rewritten("c.js", "", "util\n"),
                  rewritten("util.js", "", "function render() {}\n")}) == Shown{"a.js > util.js"});
}

TEST_CASE("only a word that is new to the whole file ties the files that use it") {
  CHECK(waits_in(
            {rewritten("lib/text.rb", "def trim(line)\nend\n", "def trim(line)\nend\ntrim(line)\n"),
             rewritten("main.rb", "require 'lib/text'\n", "require 'lib/text'\ntrim(line)\n")}) ==
        Shown{});
}

TEST_CASE("a file waits for the new file it names, by path or by name") {
  const Written fresh = created("pkg/fresh.py", "value = 1\n");
  CHECK(waits_in({rewritten("main.py", "", "from pkg.fresh import *\n"), fresh}) ==
        Shown{"main.py > pkg/fresh.py"});
  CHECK(waits_in({rewritten("main.txt", "", "see fresh\n"), fresh}) ==
        Shown{"main.txt > pkg/fresh.py"});
  CHECK(waits_in({rewritten("main.txt", "", "see refresh and Fresh\n"), fresh}) == Shown{});
  CHECK(waits_in({rewritten("main.txt", "see fresh\n", "see fresh\nmore\n"), fresh}) == Shown{});
}

TEST_CASE("a deleted file waits for the files that stop naming it") {
  CHECK(waits_in({erased("lib/gone.h", "int gone;\n"),
                  rewritten("main.c", "#include \"lib/gone.h\"\nint a;\n", "int a;\n")}) ==
        Shown{"lib/gone.h > main.c"});
}

TEST_CASE("a renamed file and the file that follows the rename wait for each other") {
  const std::vector<Written> change{
      rewritten("main.c", "#include \"lib/was.h\"\n", "#include \"lib/now.h\"\n"),
      moved("lib/was.h", "lib/now.h", "int value;\n")};
  CHECK(waits_in(change) == Shown{"lib/now.h > main.c", "main.c > lib/now.h"});
}

TEST_CASE("two files that name each other by path wait for each other, by word neither waits") {
  CHECK(waits_in({created("a/one.ts", "import { two } from './two'\nexport const one = 1\n"),
                  created("a/two.ts", "import { one } from './one'\nexport const two = 2\n")}) ==
        Shown{"a/one.ts > a/two.ts", "a/two.ts > a/one.ts"});
  CHECK(waits_in({rewritten("first.txt", "", "second alpha\n"),
                  rewritten("second.txt", "", "first alpha\n")}) == Shown{});
}

TEST_CASE("of two files that name each other by path, the one that uses a new word waits") {
  CHECK(waits_in({rewritten("a/one.ts", "import './two'\nrender\n", "import './two'\nrender(1)\n"),
                  rewritten("a/two.ts", "import './one'\n",
                            "import './one'\nexport function render() {}\n")}) ==
        Shown{"a/one.ts > a/two.ts"});
}

TEST_CASE("of the files that gained a word, only those the user names best are waited for") {
  const Written button = rewritten("ui/button.ts", "", "export const render = 1\n");
  const Written list = rewritten("ui/list.ts", "", "export const render = 2\n");
  const Written app = rewritten("app.ts", "", "import { render } from './ui/button' // list\n");
  CHECK(waits_in({app, button, list}) == Shown{"app.ts > ui/button.ts"});
  CHECK(waits_in({button, list, app}) == Shown{"app.ts > ui/button.ts"});
  CHECK(waits_in({rewritten("app.ts", "", "render // button or list\n"), button, list}) ==
        Shown{"app.ts > ui/button.ts", "app.ts > ui/list.ts"});
}

TEST_CASE("a folder's name ties a file that uses a word its files gained") {
  const Written made = rewritten("billing/total.go", "", "func SumCents() {}\n");
  CHECK(waits_in({rewritten("cmd/main.go", "", "billing.SumCents()\n"), made}) ==
        Shown{"cmd/main.go > billing/total.go"});
  CHECK(waits_in({rewritten("cmd/main.go", "", "SumCents()\n"), made}) == Shown{});
  CHECK(waits_in({rewritten("billing/main.go", "", "billing.SumCents()\n"), made}) == Shown{});
}

TEST_CASE("a word that more than one in sixteen sampled files hold ties nothing") {
  const std::vector<Written> change{
      rewritten("main.js", "// util\n", "// util\nrender()\n"),
      rewritten("util.js", "// empty\n", "// empty\nfunction render() {}\n")};
  const Shown tied{"main.js > util.js"};
  CHECK(waits_in(change, sampled(32, 2, "render")) == tied);
  CHECK(waits_in(change, sampled(32, 3, "render")) == Shown{});
  CHECK(waits_in(change, sampled(31, 31, "render")) == tied);
  CHECK(waits_in(change, sampled(32, 3, "Render")) == tied);
}

TEST_CASE("a sampled file that the change touches doesn't make its words common") {
  const std::vector<Written> change{
      rewritten("main.js", "// util\n", "// util\nrender()\n"),
      rewritten("util.js", "// empty\n", "// empty\nfunction render() {}\n")};
  Sample sample = sampled(32, 3, "render");
  sample.paths[0] = "util.js";
  CHECK(waits_in(change, sample) == Shown{"main.js > util.js"});
}

TEST_CASE("a word ends where its letters, digits and underscores end") {
  for (const std::string last : {"a", "z", "A", "Z", "_", "0", "9"}) {
    CAPTURE(last);
    const Written main = rewritten("main.js", "// util\n", "// util\nrun" + last + "()\n");
    CHECK(waits_in({main, rewritten("util.js", "", "run()\n")}) == Shown{});
    CHECK(waits_in({main, rewritten("util.js", "", "run" + last + "()\n")}) ==
          Shown{"main.js > util.js"});
  }
}

TEST_CASE("a word keeps its case, and one of two letters ties nothing") {
  CHECK(waits_in({rewritten("main.js", "// util\n", "// util\nrender()\n"),
                  rewritten("util.js", "", "function Render() {}\n")}) == Shown{});
  CHECK(waits_in({rewritten("main.js", "// util\n", "// util\nab()\n"),
                  rewritten("util.js", "", "function ab() {}\n")}) == Shown{});
  CHECK(waits_in({rewritten("main.js", "// util\n", "// util\nabc()\n"),
                  rewritten("util.js", "", "function abc() {}\n")}) == Shown{"main.js > util.js"});
}

TEST_CASE("a common name ties a new file only to the files of its folder") {
  const Sample sample = sampled(32, 32, "index");
  const Written fresh = created("web/index.ts", "export const value = 1\n");
  CHECK(waits_in({rewritten("web/main.ts", "", "see index\n"), fresh}, sample) ==
        Shown{"web/main.ts > web/index.ts"});
  CHECK(waits_in({created("lib/first.ts", ""), rewritten("web/main.ts", "", "see index\n"), fresh},
                 sample) == Shown{"web/main.ts > web/index.ts"});
  CHECK(waits_in({rewritten("lib/main.ts", "", "see index\n"), fresh}, sample) == Shown{});
  CHECK(waits_in({rewritten("lib/main.ts", "", "from '../web/index'\n"), fresh}, sample) ==
        Shown{"lib/main.ts > web/index.ts"});
}

TEST_CASE("a new file whose name other files share goes by its folder's name too") {
  const std::vector<Written> change{rewritten("main.ts", "", "import { value } from './web'\n"),
                                    created("web/index.ts", "export const other = 1\n")};
  Sample sample = sampled(1, 0, "");
  CHECK(waits_in(change, sample) == Shown{});
  sample.paths[0] = "docs/index.md";
  CHECK(waits_in(change, sample) == Shown{"main.ts > web/index.ts"});
  CHECK(waits_in({rewritten("lib/main.ts", "", "see ../../web\n"), created("index.ts", "")},
                 sample) == Shown{});
}

TEST_CASE("config, docs, images and links wait and are waited for like code") {
  Written image = created("img/logo.png", "");
  image.file.binary(true);
  CHECK(waits_in({rewritten("package.json", "{}\n", "{ \"main\": \"lib/start.js\" }\n"),
                  created("lib/start.js", "run()\n"),
                  rewritten("notes.md", "", "![logo](img/logo.png)\n"), image}) ==
        Shown{"notes.md > img/logo.png", "package.json > lib/start.js"});
  Written link = created("latest", "lib/start.js\n");
  link.file.link(true);
  link.after = "";
  CHECK(waits_in({link, created("lib/start.js", "run()\n")}) == Shown{"latest > lib/start.js"});
  Written led = rewritten("latest", "lib/old.js\n", "lib/fresh.js\n");
  led.file.link(true);
  CHECK(waits_in({rewritten("main.js", "", "latest.fresh()\n"), led}) == Shown{});
}

TEST_CASE("what the bytes of an image happen to say names nothing") {
  Written image = created("img/logo.png", "");
  image.file.binary(true);
  image.after = "app/main.js\n";
  CHECK(waits_in({rewritten("app/main.js", "", "show logo\n"), image}) ==
        Shown{"app/main.js > img/logo.png"});
}

TEST_CASE("the file that names the other less clearly is the one waited for") {
  const Written main = rewritten("app/main.js", "", "fresh()\n");
  CHECK(waits_in({main, created("lib/fresh.js", "run()\n")}) ==
        Shown{"app/main.js > lib/fresh.js"});
  CHECK(waits_in({main, created("lib/fresh.js", "import '../app/main'\n")}) == Shown{});
}

TEST_CASE("a name with a dash in it ties a file that uses a word its file gained") {
  CHECK(waits_in({rewritten("app/main.ts", "", "import { render } from 'old-part'\n"),
                  rewritten("lib/old-part.ts", "", "export render\n")}) ==
        Shown{"app/main.ts > lib/old-part.ts"});
}

TEST_CASE("a file waits for the change that takes its path off the start of a line") {
  CHECK(waits_in({rewritten("list.txt", "lib/part.ts\n", ""), erased("lib/part.ts", "run()\n")},
                 sampled(32, 32, "part")) == Shown{"lib/part.ts > list.txt"});
}

TEST_CASE("a file's own name and its folders name no other file") {
  CHECK(waits_in({created("lib/part.ts", "see ./part.ts\n")}) == Shown{});
  CHECK(waits_in({rewritten("lib/index.ts", "", "see web index\n"), created("web/index.ts", "")}) ==
        Shown{});
  const Written fresh = created("lib/part.ts", "run()\n");
  CHECK(waits_in({rewritten("app/main.ts", "", "part\n"), fresh}) ==
        Shown{"app/main.ts > lib/part.ts"});
  CHECK(waits_in({rewritten("app/part.ts", "", "part\n"), fresh}) == Shown{});
  CHECK(waits_in({rewritten("part/main.ts", "", "part\n"), fresh}) == Shown{});
}

TEST_CASE("a wait by path is stronger than one by name, and one by folder is the weakest") {
  using Steps = std::vector<std::size_t>;
  const auto steps = [](const std::string& text) {
    Steps found;
    for (const plan_detail::Graph& step :
         links_in({rewritten("main.go", "", text),
                   rewritten("billing/total.go", "", "func SumCents() {}\n")},
                  {})
             .waits) {
      found.push_back(step.front().size());
    }
    return found;
  };
  CHECK(steps("SumCents in billing/total.go\n") == Steps{1, 0, 0});
  CHECK(steps("total.SumCents()\n") == Steps{0, 1, 0});
  CHECK(steps("billing.SumCents()\n") == Steps{0, 0, 1});
}
}
