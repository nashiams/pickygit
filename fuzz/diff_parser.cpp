#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "core/diff/diff.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::span<const std::uint8_t> input(data, size);
  const std::string text(input.begin(), input.end());
  static_cast<void>(pickygit::parse_diff(text));
  return 0;
}
