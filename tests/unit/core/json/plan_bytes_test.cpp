#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "changes.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "fixture.hpp"

namespace pickygit {
TEST_CASE("plan.json reaches the disk byte for byte, one line ending in a line feed") {
  const std::vector<ChangedFile> files{Change("src/a.cpp").hunk(3, 1)};
  const SavedPlan saved{
      .base = std::string(40, 'a'), .tree = std::string(40, 'b'), .plan = plan(files)};
  const std::string text = write_plan_json(files, saved);
  const std::string bytes = through_file(text);
  CHECK(bytes == text);
  CHECK(bytes.ends_with('\n'));
  CHECK(bytes.find('\n') == bytes.size() - 1);
  CHECK(bytes.find('\r') == std::string::npos);
}
}
