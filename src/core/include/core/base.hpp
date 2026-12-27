#pragma once
#include <concepts>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
namespace pickygit {
enum class Exit { ok, problems, usage, repo_changed, bug };
struct Error {
  Exit exit;
  std::string message;
};
template <class T>
using Result = std::expected<T, Error>;
[[noreturn]] void fail(std::string_view expr,
                       std::source_location where = std::source_location::current());
template <std::unsigned_integral Number = std::uint32_t>
std::optional<Number> to_number(std::string_view digits) {
  Number value = 0;
  for (const char digit : digits) {
    const auto next = static_cast<Number>(digit - '0');
    if (digit < '0' || digit > '9' || value > ((std::numeric_limits<Number>::max)() - next) / 10) {
      return std::nullopt;
    }
    value = static_cast<Number>(value * 10 + next);
  }
  return digits.empty() ? std::nullopt : std::optional<Number>(value);
}
}
#define PICKYGIT_ASSERT(cond) ((cond) ? void() : ::pickygit::fail(#cond))
