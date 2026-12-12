#include <doctest/doctest.h>

#include "core/base.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  PICKYGIT_ASSERT(binary_streams());
  return doctest::Context(argc, argv).run();
}
