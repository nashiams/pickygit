#include <cstddef>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include "cli/cli.hpp"
#include "core/base.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  if (!binary_streams()) {
    std::cerr << "pickygit: cannot set binary output\n";
    return static_cast<int>(pickygit::Exit::problems);
  }
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  return pickygit::run_cli(std::vector<std::string>(args.begin(), args.end()));
}
