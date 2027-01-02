#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/names/written.hpp"

namespace pickygit {
namespace {
bool by_path(const std::string& user, const std::string& text, const std::string& path,
             const Sample& sample = {}) {
  const Links links = links_in({rewritten(user, "", text + "\n"), created(path, "")}, sample);
  return links.waits[0][0] == std::vector<std::uint32_t>{1};
}
}

TEST_CASE("a path names a file however its language writes it") {
  for (const std::string text :
       {"'./deep/part'", "\"../lib/deep/part.ts\"", "lib/deep/part", "<deep/part.ts>",
        "deep/part.js", "use lib::deep::part::{run}", "import lib.deep.part", "lib\\deep\\part",
        "path:./deep/part.ts", "from .deep.part", "from ..lib.deep.part", "see part.ts.",
        "././deep/../deep/part.ts", "deep//part", "`lib/deep/part`", "deep/part->run()"}) {
    CAPTURE(text);
    CHECK(by_path("lib/main.ts", text, "lib/deep/part.ts"));
  }
}

TEST_CASE("a path that ends in another name, or leaves the repo, names nothing") {
  for (const std::string text :
       {"part", "deep part", "deep/party.ts", "deep/part/more.ts", "xdeep/part", "part.js",
        "deep:part", "../../../part/x", "-./", "::"}) {
    CAPTURE(text);
    CHECK_FALSE(by_path("lib/main.ts", text, "lib/deep/part.ts"));
  }
}

TEST_CASE("a path is read from the folder of the file that holds it") {
  CHECK(by_path("lib/main.ts", "./part", "lib/part.ts"));
  CHECK_FALSE(by_path("app/main.ts", "./part", "lib/part.ts"));
  CHECK(by_path("app/main.ts", "../part", "part.ts"));
  CHECK(by_path("main.ts", "./part", "part.ts"));
  CHECK_FALSE(by_path("lib/main.ts", "../../part", "part.ts"));
  CHECK(by_path("lib/main.ts", "./part.test", "lib/part.test.ts"));
}

TEST_CASE("a name with a dot or a dash in it is read like a path") {
  CHECK(by_path("lib/main.ts", "see old-part", "lib/old-part.ts"));
  CHECK(by_path("lib/main.ts", "part.js", "lib/part.ts"));
  CHECK_FALSE(by_path("app/main.ts", "part.js", "lib/part.ts"));
  CHECK_FALSE(by_path("lib/main.ts", "key:index", "lib/index.ts"));
}

TEST_CASE("dots before a name lead up from the folder of the file that holds it") {
  CHECK(by_path("lib/main.py", "from .part", "lib/part.py"));
  CHECK_FALSE(by_path("lib/main.py", "from .part", "part.py"));
  CHECK(by_path("lib/main.py", "from ..part", "part.py"));
  CHECK_FALSE(by_path("lib/main.py", "from ..part", "lib/part.py"));
  CHECK(by_path("app/main.py", "see ...part.py", "lib/part.py"));
}

TEST_CASE("the end of a path names a file in any folder, whatever its ending") {
  CHECK(by_path("app/main.ts", "deep/part.js", "lib/deep/part.ts"));
  CHECK(by_path("app/main.ts", "../deep/part.ts", "lib/deep/part.ts"));
  CHECK(by_path("app/main.ts", "lib/A-Z.z_a/09.ts", "lib/A-Z.z_a/09.ts"));
}

TEST_CASE("the path of a folder names the file that stands for it") {
  Sample sample = sampled(1, 0, "");
  CHECK_FALSE(by_path("main.ts", "from './web'", "web/index.ts", sample));
  sample.paths[0] = "docs/index.md";
  CHECK(by_path("main.ts", "from './web'", "web/index.ts", sample));
}

TEST_CASE("colons lead into a folder only between two names") {
  CHECK(by_path("lib/main.rs", "d::part", "lib/d/part.rs"));
  CHECK(by_path("lib/main.rs", "::deep::part", "lib/deep/part.rs"));
  CHECK_FALSE(by_path("lib/main.rs", "::part", "lib/part.rs"));
  CHECK_FALSE(by_path("lib/main.rs", "a ::part", "lib/part.rs"));
  CHECK_FALSE(by_path("lib/main.rs", "a=::part", "lib/part.rs"));
}

TEST_CASE("a name with no ending is a word, and one with a leading dot is whole") {
  CHECK(waits_in({rewritten("docs/build.md", "", "see Makefile\n"),
                  created("Makefile", "all:\n")}) == Shown{"docs/build.md > Makefile"});
  CHECK(waits_in({rewritten("docs/build.md", "", "see .env\n"), created(".env", "A=1\n")}) ==
        Shown{});
  CHECK(waits_in({rewritten("docs/build.md", "", "see ../.env\n"), created(".env", "A=1\n")}) ==
        Shown{"docs/build.md > .env"});
}
}
