#include <cstddef>
#include <iostream>
#include <span>
#include <string_view>

#include "core/base.hpp"
#include "core/version.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  if (!binary_streams()) {
    std::cerr << "pickygit: cannot set binary output\n";
    return static_cast<int>(pickygit::Exit::problems);
  }
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  if (args.size() == 2 && std::string_view(args[1]) == "--version") {
    std::cout << "pickygit " << pickygit::version() << '\n' << std::flush;
    if (!std::cout) {
      std::cerr << "pickygit: cannot write to stdout\n";
      return static_cast<int>(pickygit::Exit::problems);
    }
    return static_cast<int>(pickygit::Exit::ok);
  }
  std::cerr << "usage: pickygit --version\n";
  return static_cast<int>(pickygit::Exit::usage);
}
