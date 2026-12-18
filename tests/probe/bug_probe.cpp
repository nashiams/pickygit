#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>

#include "core/base.hpp"

bool binary_streams();

namespace {
std::string decoded(std::string_view argument) {
  constexpr std::string_view digits = "0123456789ABCDEF";
  PICKYGIT_ASSERT(argument.starts_with("0x"));
  std::string bytes;
  for (std::size_t at = 2; at + 1 < argument.size(); at += 2) {
    bytes += static_cast<char>(digits.find(argument[at]) * 16 + digits.find(argument[at + 1]));
  }
  return bytes;
}
}

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  const bool binary = binary_streams();
  PICKYGIT_ASSERT(binary);
  PICKYGIT_ASSERT(args.size() == 3);
  const std::string out = decoded(args[1]);
  if (std::fwrite(out.data(), 1, out.size(), stdout) != out.size()) {
    return static_cast<int>(pickygit::Exit::problems);
  }
  pickygit::fail(decoded(args[2]));
}
