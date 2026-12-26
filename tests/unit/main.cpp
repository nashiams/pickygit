#include <doctest/doctest.h>

#include <cstddef>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "corpus.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  static_cast<void>(pickygit::corpus_folder(std::vector<std::string>(args.begin(), args.end())));
  if (!binary_streams()) {
    std::cerr << "pickygit: cannot set binary output\n";
    return static_cast<int>(pickygit::Exit::problems);
  }
  return doctest::Context(argc, argv).run();
}
