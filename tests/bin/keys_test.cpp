#include <doctest/doctest.h>

#include <ranges>
#include <string>
#include <string_view>

#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
namespace {
std::string keys_only(std::string_view log) {
  std::string out{};
  for (const auto line : std::views::split(log, '\n')) {
    const std::string_view key(line.begin(), line.end());
    if (!key.empty() && key != "00") {
      out.append(key).append("\n");
    }
  }
  return out;
}
}

TEST_CASE("enter and ctrl+j arrive as two keys") {
  const Ran ran = run_program({programs().keys_probe}, ".", "\r\nq");
  CHECK(ran.status == 0);
  CHECK(keys_only(ran.err) == "0D\n0A\n71\n");
}
}
