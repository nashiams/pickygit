#include <doctest/doctest.h>

#include <iostream>

#include "core/base.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  if (!binary_streams()) {
    std::cerr << "pickygit: cannot set binary output\n";
    return static_cast<int>(pickygit::Exit::problems);
  }
  return doctest::Context(argc, argv).run();
}
