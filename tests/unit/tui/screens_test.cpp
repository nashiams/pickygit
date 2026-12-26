#include <doctest/doctest.h>

#include "corpus.hpp"
#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("a real change at normal, half and full size") {
  const State normal{real_diff("cobra", 2, {"bash_completions.go", "cobra.go"}), 1, View::normal};
  CHECK(approved("normal", normal));
  State half = normal;
  half.view = View::half;
  CHECK(approved("half", half));
  State full = normal;
  full.view = View::full;
  CHECK(approved("full", full));
}

TEST_CASE("a deleted file with CRLF lines and a byte order mark") {
  CHECK(
      approved("crlf", {real_diff("ripgrep", 4, {"grep/src/data/sherlock.txt"}), 0, View::normal}));
}

TEST_CASE("a renamed file") {
  CHECK(approved("rename", {real_diff("tigerbeetle", 4,
                                      {"src/stdx/benchmark/bench.zig", "src/testing/bench.zig"}),
                            0, View::full}));
}

TEST_CASE("a binary file") {
  CHECK(approved("binary",
                 {real_diff("flask", 4, {"docs/_static/pycharm-run-config.png"}), 0, View::full}));
}

TEST_CASE("a last line without a newline") {
  CHECK(approved("no-newline",
                 {real_diff("hono", 4, {"src/jsx/jsx-runtime.test.tsx"}), 0, View::full}));
}
}
