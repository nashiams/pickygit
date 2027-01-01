#include <chrono>
#include <cstddef>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include "check/check.hpp"
#include "core/base.hpp"

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  if (args.size() < 3) {
    return static_cast<int>(pickygit::Exit::usage);
  }
  const std::vector<std::string> given(args.begin(), args.end());
  const pickygit::Result<pickygit::Program> program =
      pickygit::start({.args = {given.begin() + 2, given.end()}, .folder = ".", .log = given[1]});
  if (!program) {
    std::cout << program.error().message << '\n';
    return static_cast<int>(program.error().exit);
  }
  const bool ended = program->wait(std::chrono::minutes(2)).has_value();
  return static_cast<int>(ended ? pickygit::Exit::ok : pickygit::Exit::bug);
}
