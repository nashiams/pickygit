#include <doctest/doctest.h>

#include "core/base.hpp"

bool binary_streams();

int main(int argc, char* argv[]) {
  const bool binary = binary_streams();
  PICKYGIT_ASSERT(binary);
  doctest::Context context(argc, argv);
  return context.run();
}
