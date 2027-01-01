#include <doctest/doctest.h>

#include <chrono>
#include <thread>

#include "app/patiently.hpp"

namespace pickygit {
TEST_CASE("what keeps failing is tried for 2 s, however long one try takes") {
  for (const std::chrono::milliseconds one_try :
       {std::chrono::milliseconds(0), std::chrono::milliseconds(100)}) {
    CAPTURE(one_try.count());
    const auto began = std::chrono::steady_clock::now();
    CHECK(!patiently([one_try] {
      std::this_thread::sleep_for(one_try);
      return false;
    }));
    const auto waited = std::chrono::steady_clock::now() - began;
    CHECK(waited >= std::chrono::milliseconds(2000));
    CHECK(waited < std::chrono::milliseconds(2900));
  }
}
}
