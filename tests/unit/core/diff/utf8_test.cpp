#include <doctest/doctest.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/utf8.hpp"

namespace pickygit {
namespace {
std::optional<std::string> shown(std::string_view path) {
  const std::array<std::string, 1> paths{std::string(path)};
  return first_non_utf8(paths);
}
}

TEST_CASE("ascii and valid two-, three- and four-byte sequences pass") {
  const std::vector<std::string> paths{"src/main.cpp", "\x01\x7F", "caf\xC3\xA9", "\xE2\x82\xAC",
                                       "\xF0\x9F\x98\x80"};
  CHECK(first_non_utf8(paths) == std::nullopt);
  CHECK(first_non_utf8({}) == std::nullopt);
}

TEST_CASE("every lead byte range passes at both ends of its lead and second byte ranges") {
  const std::vector<std::string> paths{
      "\xC2\x80",         "\xC2\xBF",         "\xDF\x80",         "\xDF\xBF",
      "\xE0\xA0\x80",     "\xE0\xBF\xBF",     "\xE1\x80\x80",     "\xE1\xBF\xBF",
      "\xEC\x80\x80",     "\xEC\xBF\xBF",     "\xED\x80\x80",     "\xED\x9F\xBF",
      "\xEE\x80\x80",     "\xEE\xBF\xBF",     "\xEF\x80\x80",     "\xEF\xBF\xBF",
      "\xF0\x90\x80\x80", "\xF0\xBF\xBF\xBF", "\xF1\x80\x80\x80", "\xF1\xBF\xBF\xBF",
      "\xF3\x80\x80\x80", "\xF3\xBF\xBF\xBF", "\xF4\x80\x80\x80", "\xF4\x8F\xBF\xBF"};
  for (const std::string& path : paths) {
    CHECK(shown(path) == std::nullopt);
  }
}

TEST_CASE("a lone continuation byte or a byte that never starts a sequence is escaped") {
  CHECK(shown("a\xFF"
              "b") == "a\\xFFb");
  CHECK(shown("a\x80"
              "b") == "a\\x80b");
  CHECK(shown("\xBF") == "\\xBF");
  CHECK(shown("\xF5\x80\x80\x80") == "\\xF5\\x80\\x80\\x80");
}

TEST_CASE("a truncated sequence is escaped byte by byte") {
  CHECK(shown("\xE2\x82") == "\\xE2\\x82");
  CHECK(shown("\xE2\x82"
              "b") == "\\xE2\\x82b");
  CHECK(shown("\xE2\x82\xC0") == "\\xE2\\x82\\xC0");
  CHECK(shown("\xF0\x9F\x98") == "\\xF0\\x9F\\x98");
}

TEST_CASE("overlong forms and values past U+10FFFF are escaped") {
  CHECK(shown("\xC0\xAF") == "\\xC0\\xAF");
  CHECK(shown("\xC1\xBF") == "\\xC1\\xBF");
  CHECK(shown("\xE0\x9F\xBF") == "\\xE0\\x9F\\xBF");
  CHECK(shown("\xF0\x8F\xBF\xBF") == "\\xF0\\x8F\\xBF\\xBF");
  CHECK(shown("\xF4\x90\x80\x80") == "\\xF4\\x90\\x80\\x80");
}

TEST_CASE("an encoded surrogate is escaped") {
  CHECK(shown("\xED\xA0\x80") == "\\xED\\xA0\\x80");
  CHECK(shown("\xED\xBF\xBF") == "\\xED\\xBF\\xBF");
}

TEST_CASE("a later byte just outside its range is escaped") {
  CHECK(shown("\xC3\x7F") == "\\xC3\x7F");
  CHECK(shown("\xC3\xC0") == "\\xC3\\xC0");
  CHECK(shown("\xE0\xC0\x80") == "\\xE0\\xC0\\x80");
  CHECK(shown("\xE2\x7F\x80") == "\\xE2\x7F\\x80");
  CHECK(shown("\xE2\xC0\x80") == "\\xE2\\xC0\\x80");
  CHECK(shown("\xED\x7F\x80") == "\\xED\x7F\\x80");
  CHECK(shown("\xEE\x7F\x80") == "\\xEE\x7F\\x80");
  CHECK(shown("\xEF\xC0\x80") == "\\xEF\\xC0\\x80");
  CHECK(shown("\xF0\xC0\x80\x80") == "\\xF0\\xC0\\x80\\x80");
  CHECK(shown("\xF2\x7F\x80\x80") == "\\xF2\x7F\\x80\\x80");
  CHECK(shown("\xF2\xC0\x80\x80") == "\\xF2\\xC0\\x80\\x80");
  CHECK(shown("\xF4\x7F\x80\x80") == "\\xF4\x7F\\x80\\x80");
  CHECK(shown("\xE2\x82\x7F") == "\\xE2\\x82\x7F");
  CHECK(shown("\xF1\x80\x80\x7F") == "\\xF1\\x80\\x80\x7F");
}

TEST_CASE("valid characters next to a bad byte stay as they are") {
  CHECK(shown("\xC3\xA9\xFF\xE2\x82\xAC") == "\xC3\xA9\\xFF\xE2\x82\xAC");
  CHECK(shown("\xF0\x9F\x98\x80\x80") == "\xF0\x9F\x98\x80\\x80");
  CHECK(shown("\xEE\x80\x80\xEF\xBF\xBF\x80") == "\xEE\x80\x80\xEF\xBF\xBF\\x80");
}

TEST_CASE("the first path that is not utf-8 comes back") {
  const std::vector<std::string> paths{"ok",
                                       "a\xFF"
                                       "b",
                                       "c\xFE"};
  CHECK(first_non_utf8(paths) == "a\\xFFb");
}
}
