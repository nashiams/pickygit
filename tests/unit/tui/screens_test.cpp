#include <doctest/doctest.h>

#include "corpus.hpp"
#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("a real change at normal, half and full size") {
  const State normal{
      real_diff("cobra", "db3ddb5cf4..c8289c1030", {"completions.go", "doc/md_docs.go"}), 1,
      View::normal};
  CHECK(approved("normal", normal));
  State half = normal;
  half.view = View::half;
  CHECK(approved("half", half));
  State full = normal;
  full.view = View::full;
  CHECK(approved("full", full));
}

TEST_CASE("wide characters and long lines") {
  CHECK(approved("wide", {real_diff("hono", "602ee7762c..92a154668f",
                                    {"adapters/aws-lambda/src/handler.test.ts"}),
                          0, View::full}));
}

TEST_CASE("a deleted file with CRLF lines and a byte order mark") {
  CHECK(approved("crlf",
                 {real_diff("ripgrep", "6799dcfc0e..7eaaa04c69", {"grep/src/data/sherlock.txt"}), 0,
                  View::normal}));
}

TEST_CASE("a renamed file") {
  CHECK(approved("rename", {real_diff("tigerbeetle", "cc1c06a924..ae0bcbc7e3",
                                      {"src/stdx/benchmark/bench.zig", "src/testing/bench.zig"}),
                            0, View::full}));
}

TEST_CASE("a binary file") {
  CHECK(approved("binary", {real_diff("flask", "65b0eef303..b17bb9ed56",
                                      {"docs/_static/pycharm-run-config.png"}),
                            0, View::full}));
}

TEST_CASE("a last line without a newline") {
  CHECK(approved("no-newline",
                 {real_diff("hono", "a3dfe0f87a..ca6f365110", {"src/jsx/jsx-runtime.test.tsx"}), 0,
                  View::full}));
}

TEST_CASE("a last line that changes, with no newline on either side") {
  CHECK(approved(
      "no-newline-edit",
      {real_commit("tigerbeetle", "795dab3dc2", {"src/clients/go/.gitignore"}), 0, View::full}));
}
}
