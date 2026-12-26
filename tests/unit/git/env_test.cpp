#include <doctest/doctest.h>

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "fixture.hpp"
#include "git/env.hpp"
#include "git/git.hpp"

namespace pickygit {
TEST_CASE("a variable's name is matched as it is spelled, and in any case on Windows") {
  CHECK(same_name("PATH", "PATH"));
  CHECK(same_name("Path", "PATH") == !posix());
  CHECK(!same_name("PATH", "PATHS"));
  CHECK(!same_name("PATHS", "PATH"));
  CHECK(!same_name("PATH", "PAT_"));
}

TEST_CASE("a child's environment is pickygit's own with each change made once") {
  CHECK(set_variable("PICKYGIT_ONE", "a=b"));
  CHECK(set_variable("PICKYGIT_TWO", ""));
  const Environment own = own_environment();
  CHECK(std::ranges::count(own, std::pair<std::string, std::string>{"PICKYGIT_ONE", "a=b"}) == 1);
  CHECK(std::ranges::count(own, std::pair<std::string, std::string>{"PICKYGIT_TWO", ""}) == 1);
  Environment expected{};
  std::ranges::copy_if(own, std::back_inserter(expected), [](const auto& variable) {
    return variable.first != "PICKYGIT_ONE" && variable.first != "PICKYGIT_TWO";
  });
  expected.emplace_back("PICKYGIT_TWO", "two");
  expected.emplace_back("PICKYGIT_THREE", "3");
  CHECK(environment_with({{.name = "PICKYGIT_ONE", .value = std::nullopt},
                          {.name = "PICKYGIT_TWO", .value = "two"},
                          {.name = "PICKYGIT_THREE", .value = "3"}}) == expected);
  CHECK(environment_with({}) == own);
  CHECK(remove_variable("PICKYGIT_ONE"));
  CHECK(remove_variable("PICKYGIT_TWO"));
  CHECK(std::ranges::none_of(own_environment(), [](const auto& variable) {
    return variable.first == "PICKYGIT_ONE" || variable.first == "PICKYGIT_TWO";
  }));
}
}
