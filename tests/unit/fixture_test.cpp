#include <doctest/doctest.h>

#include <optional>
#include <string>

#include "fixture.hpp"

namespace pickygit {
TEST_CASE("a variable a test sets goes back to its value, to empty or to unset") {
  const std::string name = "PICKYGIT_FIXTURE_TEST";
  for (const std::optional<std::string>& before :
       {std::optional<std::string>("old"), std::optional<std::string>(""),
        std::optional<std::string>()}) {
    const Variables outer({{name, before}});
    {
      const Variables inner({{name, "new"}});
      CHECK((environment(name) == "new"));
    }
    CHECK((environment(name) == before));
  }
}
}
