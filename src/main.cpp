#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "cli/cli.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  return pickygit::run_cli(std::vector<std::string>(args.begin(), args.end()), binary_streams());
}
