#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "changes.hpp"

namespace pickygit {
namespace {
Change both_ways(const std::string& path, const std::vector<std::string>& imports) {
  return Change(path).uses(imports).used(imports);
}

Change renamed(const std::string& path, const std::vector<std::string>& imports) {
  return both_ways(path, imports).from("tests/before.rs");
}

Change chmodded(const std::string& path, const std::vector<std::string>& imports) {
  return both_ways(path, imports).new_mode("100755");
}

std::set<Shown> in_any_order(const std::vector<ChangedFile>& files) {
  std::vector<std::uint32_t> order;
  for (const std::uint32_t at : plan_detail::indexes(files.size())) {
    order.push_back(at);
  }
  std::set<Shown> plans;
  for (bool more = true; more; more = std::ranges::next_permutation(order).found) {
    std::vector<ChangedFile> turned;
    for (const std::uint32_t at : order) {
      turned.push_back(files[at]);
    }
    plans.insert(shown(turned));
  }
  return plans;
}
}

TEST_CASE("a test that is only renamed goes with its file when the two import each other") {
  CHECK(in_any_order({config("a.json"), both_ways("src/x.rs", {"tests/y.rs"}),
                      renamed("tests/y.rs", {"src/x.rs"})}) ==
        std::set{Shown{"a.json", "src/x.rs tests/y.rs"}});
}

TEST_CASE("a test that is only chmodded goes with its file when the two import each other") {
  CHECK(in_any_order({config("a.json"), both_ways("src/x.rs", {"tests/y.rs"}),
                      chmodded("tests/y.rs", {"src/x.rs"})}) ==
        std::set{Shown{"a.json", "src/x.rs tests/y.rs"}});
}

TEST_CASE("a renamed test in a loop goes with the first file that needs it") {
  CHECK(in_any_order({config("a.json"), Change("src/m.rs").uses({"tests/y.rs"}),
                      both_ways("src/x.rs", {"tests/y.rs"}).uses({"src/m.rs"}),
                      renamed("tests/y.rs", {"src/x.rs"})}) ==
        std::set{Shown{"a.json", "src/m.rs tests/y.rs", "src/x.rs"}});
}

TEST_CASE("renamed tests in a loop that runs through each other go with the file they test") {
  CHECK(
      in_any_order({config("a.json"), both_ways("src/x.rs", {"tests/y.rs"}),
                    renamed("tests/y.rs", {"tests/z.rs"}), renamed("tests/z.rs", {"src/x.rs"})}) ==
      std::set{Shown{"a.json", "src/x.rs tests/y.rs tests/z.rs"}});
}

TEST_CASE("a renamed test in a loop goes with its file when that import matches other files too") {
  CHECK(in_any_order({config("a.json"), Change("src/x.rs").tails({"y.rs"}).used_tails({"y.rs"}),
                      Change("lib/y.rs"), renamed("tests/y.rs", {"src/x.rs"})}) ==
        std::set{Shown{"a.json", "lib/y.rs", "src/x.rs tests/y.rs"}});
}
}
