#include <doctest/doctest.h>

#include <string>

#include "lang/lang.hpp"

namespace pickygit {
TEST_CASE("a file's ending says whether its language is known") {
  for (const std::string ending : {"ts", "tsx", "mts", "cts", "js", "jsx", "mjs", "cjs", "cpp",
                                   "hpp", "h", "cc", "cxx", "ipp", "rs", "py", "go"}) {
    CAPTURE(ending);
    CHECK(language_of("src/main." + ending));
  }
  CHECK_FALSE(language_of("notes.md"));
  CHECK_FALSE(language_of("Makefile"));
  CHECK_FALSE(language_of(""));
}
}
