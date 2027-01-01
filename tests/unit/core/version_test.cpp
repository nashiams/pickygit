#include <doctest/doctest.h>

#include "core/version.hpp"

TEST_CASE("version is the project version") { CHECK(pickygit::version() == "0.3.0"); }
