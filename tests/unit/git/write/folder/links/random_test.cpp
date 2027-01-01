#include <doctest/doctest.h>

#include "git/write/folder/links/random_links.hpp"

namespace pickygit {
TEST_CASE("random moves change nothing behind random links and leave no dropped file") {
  CHECK(first_harm(1, 25) == "");
  CHECK(first_harm(2, 10) == "");
}
}
