#include <doctest/doctest.h>

#include <string>

#include "lang/lang.hpp"

namespace pickygit {
TEST_CASE("a file's ending says whether it is code") {
  for (const std::string ending : {"ts", "tsx", "mts", "cts", "js", "jsx", "mjs", "cjs", "cpp",
                                   "hpp", "h", "cc", "cxx", "ipp", "rs", "py", "go"}) {
    CAPTURE(ending);
    CHECK(is_code("src/main." + ending));
  }
  CHECK_FALSE(is_code("notes.md"));
  CHECK_FALSE(is_code("Makefile"));
  CHECK_FALSE(is_code(""));
}
}
