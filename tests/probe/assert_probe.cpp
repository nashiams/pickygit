#include <cstddef>
#include <cstdio>
#include <span>
#include <string_view>

#include "core/base.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  const bool binary = binary_streams();
  PICKYGIT_ASSERT(binary);
  if (args.size() > 2 && std::fputs("kept\n", stdout) == EOF) {
    return static_cast<int>(pickygit::Exit::problems);
  }
  PICKYGIT_ASSERT(args.size() < 2 || std::string_view("\"\\").empty());
  if (std::fputs("continued\n", stdout) == EOF) {
    return static_cast<int>(pickygit::Exit::problems);
  }
  return static_cast<int>(pickygit::Exit::ok);
}
