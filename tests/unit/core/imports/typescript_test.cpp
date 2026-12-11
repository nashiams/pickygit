#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
using Paths = std::vector<std::string>;

Paths found(const Paths& changed, const std::string& importer, const std::string& specifier) {
  return matched(Language::typescript, changed, importer, specifier);
}

Import all(Match match, const Paths& texts) {
  Import import;
  for (const std::string& text : texts) {
    import.push_back(Candidate{.match = match, .text = text});
  }
  return import;
}
}

TEST_CASE("a relative specifier gives full paths: as written, each extension, then index") {
  CHECK(candidates(Language::typescript, "a/b/m.ts", "./x") ==
        all(Match::path, {"a/b/x", "a/b/x.ts", "a/b/x.tsx", "a/b/x.mts", "a/b/x.cts", "a/b/x.js",
                          "a/b/x.jsx", "a/b/x.mjs", "a/b/x.cjs", "a/b/x/index.ts",
                          "a/b/x/index.tsx", "a/b/x/index.mts", "a/b/x/index.cts", "a/b/x/index.js",
                          "a/b/x/index.jsx", "a/b/x/index.mjs", "a/b/x/index.cjs"}));
}

TEST_CASE("a bare specifier gives the same candidates as suffixes") {
  CHECK(
      candidates(Language::typescript, "a/b/m.ts", "pkg/z") ==
      all(Match::suffix, {"pkg/z", "pkg/z.ts", "pkg/z.tsx", "pkg/z.mts", "pkg/z.cts", "pkg/z.js",
                          "pkg/z.jsx", "pkg/z.mjs", "pkg/z.cjs", "pkg/z/index.ts",
                          "pkg/z/index.tsx", "pkg/z/index.mts", "pkg/z/index.cts", "pkg/z/index.js",
                          "pkg/z/index.jsx", "pkg/z/index.mjs", "pkg/z/index.cjs"}));
  CHECK(found({"src/pkg/z.ts", "pkg/zz.ts", "xpkg/z.ts"}, "a/b/x.ts", "pkg/z") ==
        Paths{"src/pkg/z.ts"});
}

TEST_CASE("a javascript extension is swapped for typescript's right after the path as written") {
  CHECK(candidates(Language::typescript, "a/m.ts", "./x.js") ==
        all(Match::path,
            {"a/x.js", "a/x.ts", "a/x.tsx", "a/x.js.ts", "a/x.js.tsx", "a/x.js.mts", "a/x.js.cts",
             "a/x.js.js", "a/x.js.jsx", "a/x.js.mjs", "a/x.js.cjs", "a/x.js/index.ts",
             "a/x.js/index.tsx", "a/x.js/index.mts", "a/x.js/index.cts", "a/x.js/index.js",
             "a/x.js/index.jsx", "a/x.js/index.mjs", "a/x.js/index.cjs"}));
  CHECK(candidates(Language::typescript, "a/m.ts", "pkg/x.mjs") ==
        all(Match::suffix,
            {"pkg/x.mjs", "pkg/x.mts", "pkg/x.mjs.ts", "pkg/x.mjs.tsx", "pkg/x.mjs.mts",
             "pkg/x.mjs.cts", "pkg/x.mjs.js", "pkg/x.mjs.jsx", "pkg/x.mjs.mjs", "pkg/x.mjs.cjs",
             "pkg/x.mjs/index.ts", "pkg/x.mjs/index.tsx", "pkg/x.mjs/index.mts",
             "pkg/x.mjs/index.cts", "pkg/x.mjs/index.js", "pkg/x.mjs/index.jsx",
             "pkg/x.mjs/index.mjs", "pkg/x.mjs/index.cjs"}));
}

TEST_CASE("./x.js from a/m.ts finds a/x.ts") {
  CHECK(found({"a/x.ts", "a/x.js.ts"}, "a/m.ts", "./x.js") == Paths{"a/x.ts"});
  CHECK(found({"a/x.ts", "a/x.tsx"}, "a/m.ts", "./x.js") == Paths{"a/x.ts"});
  CHECK(found({"a/x.tsx", "a/x.js.ts"}, "a/m.ts", "./x.js") == Paths{"a/x.tsx"});
  CHECK(found({"a/x.js", "a/x.ts"}, "a/m.ts", "./x.js") == Paths{"a/x.js"});
  CHECK(found({"a/x.tsx", "a/x.ts"}, "a/m.ts", "./x.jsx") == Paths{"a/x.tsx"});
  CHECK(found({"a/x.mts", "a/x.ts"}, "a/m.ts", "./x.mjs") == Paths{"a/x.mts"});
  CHECK(found({"a/x.cts", "a/x.ts"}, "a/m.ts", "./x.cjs") == Paths{"a/x.cts"});
  CHECK(found({"src/pkg/x.ts"}, "a/m.ts", "pkg/x.js") == Paths{"src/pkg/x.ts"});
}

TEST_CASE("./ and ../ resolve against the importer's folder") {
  const Paths changed{"a/b/card-fonts.ts", "a/y.ts", "a/b/y.ts", "card-fonts.ts"};
  CHECK(found(changed, "a/b/x.ts", "./card-fonts") == Paths{"a/b/card-fonts.ts"});
  CHECK(found(changed, "a/b/x.ts", "../y") == Paths{"a/y.ts"});
  CHECK(found(changed, "a/b/x.ts", "../../card-fonts") == Paths{"card-fonts.ts"});
  CHECK(found(changed, "x.ts", "./card-fonts") == Paths{"card-fonts.ts"});
  CHECK(found(changed, "a/b/x.ts", "./b/../../y") == Paths{"a/y.ts"});
  CHECK(found(changed, "a/b/x.ts", ".//./y") == Paths{"a/b/y.ts"});
}

TEST_CASE("an extension that comes earlier wins, and the path as written beats them all") {
  CHECK(found({"a/b/c.js", "a/b/c.ts"}, "a/b/x.ts", "./c") == Paths{"a/b/c.ts"});
  CHECK(found({"a/b/c.js", "a/b/c.ts", "a/b/c"}, "a/b/x.ts", "./c") == Paths{"a/b/c"});
  CHECK(found({"a/b/c.js", "a/b/c/index.ts"}, "a/b/x.ts", "./c") == Paths{"a/b/c.js"});
  CHECK(found({"a/b/c.js"}, "a/b/x.ts", "./c.js") == Paths{"a/b/c.js"});
}

TEST_CASE("a folder resolves to its index, and . and .. are folders") {
  const Paths changed{"a/b/dir/index.ts", "a/b/index.ts", "a/index.ts", "index.ts"};
  CHECK(found(changed, "a/b/x.ts", "./dir") == Paths{"a/b/dir/index.ts"});
  CHECK(found(changed, "a/b/x.ts", "./dir/") == Paths{"a/b/dir/index.ts"});
  CHECK(found(changed, "a/b/x.ts", ".") == Paths{"a/b/index.ts"});
  CHECK(found(changed, "a/b/x.ts", "..") == Paths{"a/index.ts"});
  CHECK(found(changed, "a/x.ts", "..") == Paths{"index.ts"});
  CHECK(found(changed, "a/x.ts", "../") == Paths{"index.ts"});
}

TEST_CASE("a specifier that climbs above the repository gives no candidates") {
  CHECK(candidates(Language::typescript, "a/x.ts", "../../y").empty());
  CHECK(candidates(Language::typescript, "x.ts", "..").empty());
}

TEST_CASE("a specifier that starts with a dot but not ./ or ../ is bare") {
  const Paths changed{"src/.config/z.ts", "src/..z/w.ts"};
  CHECK(found(changed, "a/x.ts", ".config/z") == Paths{"src/.config/z.ts"});
  CHECK(found(changed, "a/x.ts", "..z/w") == Paths{"src/..z/w.ts"});
}

TEST_CASE("an empty specifier finds no index file") {
  CHECK(found({"index.ts", "src/index.ts"}, "a/x.ts", "").empty());
}
}
