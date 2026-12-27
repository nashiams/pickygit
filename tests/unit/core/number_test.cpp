#include <doctest/doctest.h>

#include <cstdint>
#include <optional>

#include "core/base.hpp"

namespace pickygit {
TEST_CASE("a number is one or more digits that fit its type") {
  CHECK(to_number("0") == 0U);
  CHECK(to_number("007") == 7U);
  CHECK(to_number("4294967295") == UINT32_MAX);
  CHECK(to_number("4294967296") == std::nullopt);
  CHECK(to_number("4294967300") == std::nullopt);
  CHECK(to_number("42949672950") == std::nullopt);
  CHECK(to_number<std::uint64_t>("4294967296") == 4294967296U);
  CHECK(to_number<std::uint64_t>("18446744073709551615") == UINT64_MAX);
  CHECK(to_number<std::uint64_t>("18446744073709551616") == std::nullopt);
  CHECK(to_number<std::uint64_t>("18446744073709551620") == std::nullopt);
  CHECK(to_number<std::uint16_t>("65535") == UINT16_MAX);
  CHECK(to_number<std::uint16_t>("65536") == std::nullopt);
}

TEST_CASE("anything but digits is not a number") {
  CHECK(to_number("") == std::nullopt);
  CHECK(to_number("/") == std::nullopt);
  CHECK(to_number(":") == std::nullopt);
  CHECK(to_number("1a") == std::nullopt);
  CHECK(to_number("-1") == std::nullopt);
  CHECK(to_number("+1") == std::nullopt);
  CHECK(to_number(" 1") == std::nullopt);
  CHECK(to_number("9") == 9U);
}
}
