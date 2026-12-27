#include <doctest/doctest.h>
#include <windows.h>

#include <optional>

#include "fixture.hpp"
#include "git/env.hpp"

namespace pickygit {
TEST_CASE("a variable that is not valid utf-16 reads with U+FFFD in place of the bad unit") {
  const Variables kept({{"PICKYGIT_LONE", std::nullopt}});
  CHECK(SetEnvironmentVariableW(L"PICKYGIT_LONE", L"C:\\nope\xD800x") != 0);
  CHECK(variable("PICKYGIT_LONE") == "C:\\nope\xEF\xBF\xBDx");
}
}
