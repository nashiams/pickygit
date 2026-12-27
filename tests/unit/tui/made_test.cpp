#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("invisible and direction-changing characters are spelled out at both ends") {
  constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 17> hidden{{
      {0x80U, 0x9FU},
      {0xADU, 0xADU},
      {0x34FU, 0x34FU},
      {0x61CU, 0x61CU},
      {0x115FU, 0x1160U},
      {0x17B4U, 0x17B5U},
      {0x180BU, 0x180FU},
      {0x200BU, 0x200FU},
      {0x2028U, 0x202EU},
      {0x2060U, 0x206FU},
      {0x3164U, 0x3164U},
      {0xFE00U, 0xFE0EU},
      {0xFEFFU, 0xFEFFU},
      {0xFFA0U, 0xFFA0U},
      {0xFFF0U, 0xFFFBU},
      {0x1BCA0U, 0x1BCA3U},
      {0xE0000U, 0xE0FFFU},
  }};
  std::vector<std::string> lines{};
  for (const auto& [first, last] : hidden) {
    lines.push_back("+x" + utf8(first - 1) + " " + utf8(first) + " " + utf8(last) + " " +
                    utf8(last + 1) + " y");
  }
  CHECK(approved("hidden", {{made_up("hidden.txt", lines)}, 0, View::normal}));
}

TEST_CASE("control bytes, bad bytes, tabs, marks and wide characters at the edge") {
  std::vector<std::string> lines{
      "+\x1b[31mred\x1b[0m and \x01 \x1f \x7f ~ end",
      "+bad \x9b \xff \xe2\x82 end",
      "+a\rb",
      "+\tA",
      "+a\tB",
      "+ab\tC",
      "+abc\tD",
      "+abcd\tE",
      "+" + utf8(0x301) + "start",
      "+cafe" + utf8(0x301) + " x",
      "+x" + utf8(0x1F525) + utf8(0xFE0F) + "!",
  };
  for (const std::size_t width : {45U, 72U, 93U}) {
    lines.push_back("+" + std::string(width - 1, 'a') + utf8(0x4E2D));
    lines.push_back("+" + std::string(width, 'b'));
  }
  CHECK(approved("controls", {{made_up("controls.txt", lines)}, 0, View::normal}));
}

TEST_CASE("changed words are found word by word") {
  const std::vector<std::string> lines{
      " context",
      "-fix1(a)",
      "+fix2(a)",
      "-foo",
      "+foo bar",
      "-call(x)",
      "+call(x)(x)",
      "-count = 10",
      "+count = 12",
      "-alpha beta",
      "+gamma delta",
      "-same start, old end",
      "+same start, new end",
      "-old start, same end",
      "+new start, same end",
      " middle",
      "-one",
      "-two",
      "-three",
      "+uno",
      "+dos",
      " between",
      "-caf" + utf8(0xE9),
      "+caf" + utf8(0xE8),
      "+extra",
      " last",
  };
  CHECK(approved("words", {{made_up("words.txt", lines)}, 0, View::full}));
}

TEST_CASE("an empty change") { CHECK(approved("empty", {})); }
}
