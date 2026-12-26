#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"

namespace pickygit {
namespace {
using Paths = std::vector<std::string>;

const Language script{.modules = Modules::script};

Paths found(const Paths& changed, const std::string& importer, const std::string& specifier) {
  return matched(changed, importer, specifier);
}

std::vector<Paths> winners(const std::string& importer, const std::string& specifier,
                           const Paths& order) {
  std::vector<Paths> won;
  for (std::size_t at = 0; at < order.size(); ++at) {
    won.push_back(found(Paths(order.begin() + static_cast<std::ptrdiff_t>(at), order.end()),
                        importer, specifier));
  }
  return won;
}

std::vector<Paths> one_each(const Paths& order) {
  std::vector<Paths> each;
  for (const std::string& path : order) {
    each.push_back(Paths{path});
  }
  return each;
}
}

TEST_CASE("a relative specifier tries full paths: as written, each extension, then index") {
  const Paths order{"a/b/x",           "a/b/x.ts",       "a/b/x.tsx",       "a/b/x.mts",
                    "a/b/x.cts",       "a/b/x.js",       "a/b/x.jsx",       "a/b/x.mjs",
                    "a/b/x.cjs",       "a/b/x/index.ts", "a/b/x/index.tsx", "a/b/x/index.mts",
                    "a/b/x/index.cts", "a/b/x/index.js", "a/b/x/index.jsx", "a/b/x/index.mjs",
                    "a/b/x/index.cjs"};
  CHECK(winners("a/b/m.ts", "./x", order) == one_each(order));
}

TEST_CASE("a bare specifier tries the same forms as suffixes") {
  const Paths order{"src/pkg/z",           "src/pkg/z.ts",        "src/pkg/z.tsx",
                    "src/pkg/z.mts",       "src/pkg/z.cts",       "src/pkg/z.js",
                    "src/pkg/z.jsx",       "src/pkg/z.mjs",       "src/pkg/z.cjs",
                    "src/pkg/z/index.ts",  "src/pkg/z/index.tsx", "src/pkg/z/index.mts",
                    "src/pkg/z/index.cts", "src/pkg/z/index.js",  "src/pkg/z/index.jsx",
                    "src/pkg/z/index.mjs", "src/pkg/z/index.cjs"};
  CHECK(winners("a/b/m.ts", "pkg/z", order) == one_each(order));
  CHECK(found({"src/pkg/z.ts", "pkg/zz.ts", "xpkg/z.ts"}, "a/b/x.ts", "pkg/z") ==
        Paths{"src/pkg/z.ts"});
}

TEST_CASE("a javascript extension is swapped for typescript's right after the path as written") {
  const Paths relative{
      "a/x.js",           "a/x.ts",           "a/x.tsx",          "a/x.js.ts",
      "a/x.js.tsx",       "a/x.js.mts",       "a/x.js.cts",       "a/x.js.js",
      "a/x.js.jsx",       "a/x.js.mjs",       "a/x.js.cjs",       "a/x.js/index.ts",
      "a/x.js/index.tsx", "a/x.js/index.mts", "a/x.js/index.cts", "a/x.js/index.js",
      "a/x.js/index.jsx", "a/x.js/index.mjs", "a/x.js/index.cjs"};
  CHECK(winners("a/m.ts", "./x.js", relative) == one_each(relative));
  const Paths bare{"src/pkg/x.mjs",           "src/pkg/x.mts",           "src/pkg/x.mjs.ts",
                   "src/pkg/x.mjs.tsx",       "src/pkg/x.mjs.mts",       "src/pkg/x.mjs.cts",
                   "src/pkg/x.mjs.js",        "src/pkg/x.mjs.jsx",       "src/pkg/x.mjs.mjs",
                   "src/pkg/x.mjs.cjs",       "src/pkg/x.mjs/index.ts",  "src/pkg/x.mjs/index.tsx",
                   "src/pkg/x.mjs/index.mts", "src/pkg/x.mjs/index.cts", "src/pkg/x.mjs/index.js",
                   "src/pkg/x.mjs/index.jsx", "src/pkg/x.mjs/index.mjs", "src/pkg/x.mjs/index.cjs"};
  CHECK(winners("a/m.ts", "pkg/x.mjs", bare) == one_each(bare));
}

TEST_CASE("jsx, mjs and cjs each swap only for their own typescript extension") {
  const Paths jsx{"a/x.jsx",           "a/x.tsx",           "a/x.jsx.ts",       "a/x.jsx.tsx",
                  "a/x.jsx.mts",       "a/x.jsx.cts",       "a/x.jsx.js",       "a/x.jsx.jsx",
                  "a/x.jsx.mjs",       "a/x.jsx.cjs",       "a/x.jsx/index.ts", "a/x.jsx/index.tsx",
                  "a/x.jsx/index.mts", "a/x.jsx/index.cts", "a/x.jsx/index.js", "a/x.jsx/index.jsx",
                  "a/x.jsx/index.mjs", "a/x.jsx/index.cjs"};
  CHECK(winners("a/m.ts", "./x.jsx", jsx) == one_each(jsx));
  const Paths cjs{"a/x.cjs",           "a/x.cts",           "a/x.cjs.ts",       "a/x.cjs.tsx",
                  "a/x.cjs.mts",       "a/x.cjs.cts",       "a/x.cjs.js",       "a/x.cjs.jsx",
                  "a/x.cjs.mjs",       "a/x.cjs.cjs",       "a/x.cjs/index.ts", "a/x.cjs/index.tsx",
                  "a/x.cjs/index.mts", "a/x.cjs/index.cts", "a/x.cjs/index.js", "a/x.cjs/index.jsx",
                  "a/x.cjs/index.mjs", "a/x.cjs/index.cjs"};
  CHECK(winners("a/m.ts", "./x.cjs", cjs) == one_each(cjs));
  const Paths mjs{"a/x.mjs", "a/x.mts", "a/x.mjs.ts"};
  CHECK(winners("a/m.ts", "./x.mjs", mjs) == one_each(mjs));
  CHECK(found({"a/x.ts"}, "a/m.ts", "./x.cjs") == Paths{});
  CHECK(found({"a/x.ts"}, "a/m.ts", "./x.jsx") == Paths{});
  CHECK(found({"a/x.mts"}, "a/m.ts", "./x.js") == Paths{});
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
  CHECK(candidates(script, "a/x.ts", "../../y").empty());
  CHECK(candidates(script, "x.ts", "..").empty());
}

TEST_CASE("a specifier that starts with a dot but not ./ or ../ is bare") {
  const Paths changed{"src/.config/z.ts", "src/..z/w.ts"};
  CHECK(found(changed, "a/x.ts", ".config/z") == Paths{"src/.config/z.ts"});
  CHECK(found(changed, "a/x.ts", "..z/w") == Paths{"src/..z/w.ts"});
}

TEST_CASE("a bare specifier matches whole path parts, not text after a dot or dash") {
  CHECK(found({"src/a.foo.ts", "src/my-foo.ts", "src/foo.ts"}, "a/m.ts", "foo") ==
        Paths{"src/foo.ts"});
  CHECK(found({"src/a.foo.ts", "src/my-foo.ts"}, "a/m.ts", "foo").empty());
}

TEST_CASE("an empty specifier finds no index file") {
  CHECK(found({"index.ts", "src/index.ts"}, "a/x.ts", "").empty());
}
}
