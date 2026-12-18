#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
namespace {
struct Drawn {
  std::string bytes;
  std::string shown;
};

constexpr std::array<std::string_view, 17> kinds{"",
                                                 "\"",
                                                 "\\",
                                                 "/",
                                                 "",
                                                 "\x7F",
                                                 "\xC3\xA9",
                                                 "\xE0\xA0\x80",
                                                 "\xE2\x80\xA8",
                                                 "\xEF\xBF\xBD",
                                                 "\xF0\x9F\x98\x80",
                                                 "\xF4\x8F\xBF\xBF",
                                                 "\xFF",
                                                 "\x80",
                                                 "\xE2\x82",
                                                 "\xC0\xAF",
                                                 "\xED\xA0\x80"};
constexpr std::size_t printable = 0;
constexpr std::size_t control = 4;
constexpr std::size_t first_invalid = 12;
constexpr std::size_t continuation = 13;
constexpr std::size_t truncated = 14;
constexpr std::array<std::size_t, 8> one_byte{0, 1, 2, 3, 4, 5, 12, 13};
constexpr std::uint32_t seeds = 120;
constexpr std::uint32_t long_seed = seeds - 1;

std::string escaped(std::string_view bytes) {
  const std::string digits = hex(bytes);
  std::string shown;
  for (std::size_t at = 0; at < digits.size(); at += 2) {
    shown += "\\x" + digits.substr(at, 2);
  }
  return shown;
}

Drawn item(std::mt19937& rng, std::size_t kind) {
  std::string bytes(kinds[kind]);
  if (kind == printable) {
    bytes = std::string(1, static_cast<char>(rng() % 95 + 32));
  }
  if (kind == control) {
    bytes = std::string(1, static_cast<char>(rng() % 32));
  }
  return {.bytes = bytes, .shown = kind >= first_invalid ? escaped(bytes) : bytes};
}

Drawn expression(std::uint32_t seed, std::mt19937& rng) {
  Drawn expr;
  const auto add = [&expr](const Drawn& next) {
    expr.bytes += next.bytes;
    expr.shown += next.shown;
  };
  if (seed < kinds.size() * 3) {
    for (std::uint32_t slot = 0; slot < 3; ++slot) {
      add(item(rng, slot == seed % 3 ? seed / 3 : printable));
    }
    return expr;
  }
  const std::size_t count = seed == long_seed ? std::size_t{3000} : rng() % 201;
  std::size_t previous = printable;
  for (std::size_t at = 0; at < count; ++at) {
    std::size_t kind = seed == long_seed ? one_byte[rng() % one_byte.size()] : rng() % kinds.size();
    if (previous == truncated && kind == continuation) {
      kind = printable;
    }
    add(item(rng, kind));
    previous = kind;
  }
  return expr;
}

std::string output(std::uint32_t seed, std::mt19937& rng) {
  constexpr std::array<std::size_t, 9> sizes{0, 1, 511, 512, 513, 4095, 4096, 4097, 6000};
  std::size_t size = rng() % 6000;
  if (seed < sizes.size()) {
    size = sizes[seed];
  } else if (rng() % 2 == 0) {
    size = sizes[rng() % sizes.size()];
  }
  std::string out;
  for (std::size_t at = 0; at < size; ++at) {
    out += static_cast<char>(rng() % 256);
  }
  return out;
}
}

TEST_CASE("a bug exit keeps stdout and writes any expression as one json line") {
  const bool full = path_exists("/dev/full");
  for (std::uint32_t seed = 0; seed < seeds; ++seed) {
    std::mt19937 rng(seed);
    const std::string out = output(seed, rng);
    const Drawn expr = expression(seed, rng);
    CAPTURE(seed);
    CAPTURE(hex(out));
    CAPTURE(hex(expr.bytes));
    const std::vector<std::string> command = bug_probe_command(out, expr.bytes);
    CHECK(cut_file(run_program(command), "bug_probe.cpp") ==
          Ran{4, out, bug_line(expr.shown, "bug_probe.cpp", 32)});
    if (full) {
      CHECK(run_program(command, ".", {}, Full::err) == Ran{4, out, ""});
    }
  }
}
}
