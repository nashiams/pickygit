#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/names/written.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
Written renamed(const std::string& path, const std::string& text) {
  return moved("tests/before.rs", path, text);
}

Written chmodded(const std::string& path, const std::string& text) {
  Written file = rewritten(path, text, text);
  file.file.new_mode("100755");
  return file;
}

std::uint32_t commit_of(const std::vector<Written>& change, const Plan& planned,
                        const std::string& path) {
  const std::vector<ChangedFile> files = files_of(change);
  const std::vector<Slot> slots = slots_of(files);
  std::uint32_t found{};
  for (const auto& [spot, pieces] : pieces_of(planned)) {
    for (const std::uint32_t at : files_in(slots, pieces)) {
      found = files[at].diff.new_path == path ? spot.commit : found;
    }
  }
  return found;
}

bool never_before(const std::vector<Written>& change, const std::string& test,
                  const std::string& file) {
  std::vector<std::uint32_t> order = plan_detail::index_list(change.size());
  bool never = true;
  for (bool more = true; more; more = std::ranges::next_permutation(order).found) {
    std::vector<Written> turned;
    for (const std::uint32_t at : order) {
      turned.push_back(change[at]);
    }
    const Plan planned = plan_of(turned);
    never = never && commit_of(turned, planned, test) >= commit_of(turned, planned, file);
  }
  return never;
}
}

TEST_CASE("a test that only moved is never in an earlier commit than its file") {
  const std::string text = "use crate::x;\nfn check() {}\n";
  const Written config = rewritten("a.json", "{}\n", "{ \"a\": 1 }\n");
  const Written file = rewritten("src/x.rs", "", "use crate::y;\nfn run() {}\n");
  CHECK(never_before({config, file, renamed("tests/y.rs", text)}, "tests/y.rs", "src/x.rs"));
  CHECK(never_before({config, file, chmodded("tests/y.rs", text)}, "tests/y.rs", "src/x.rs"));
}

TEST_CASE("a test that only moved and also names a later file goes with the one it names best") {
  const std::vector<Written> change{rewritten("src/x.rs", "", "fn run() {}\n"),
                                    rewritten("src/z.rs", "", "use crate::x;\nrun()\n"),
                                    renamed("tests/x_test.rs", "use crate::x;\nuse crate::z;\n")};
  CHECK(beside_in(change) == Shown{"tests/x_test.rs & src/x.rs"});
  CHECK(never_before(change, "tests/x_test.rs", "src/x.rs"));
}

TEST_CASE("a test that only moved goes with the file it names by path, then by the longest name") {
  const Written part = rewritten("src/part.rs", "", "fn run() {}\n");
  const Written part_two = rewritten("src/part_two.rs", "", "fn run() {}\n");
  CHECK(beside_in({part, part_two, renamed("tests/part_two_test.rs", "part part_two\n")}) ==
        Shown{"tests/part_two_test.rs & src/part_two.rs"});
  CHECK(beside_in({part, part_two, renamed("tests/part_two_test.rs", "src/part.rs part_two\n")}) ==
        Shown{"tests/part_two_test.rs & src/part.rs"});
  CHECK(beside_in({part, part_two, renamed("tests/other.rs", "part_two part\n")}) ==
        Shown{"tests/other.rs & src/part.rs"});
  CHECK(beside_in({rewritten("src/a.rs", "", "fn run() {}\n"), rewritten("src/x.rs", "", "run()\n"),
                   renamed("tests/x_test.rs", "use crate::a;\nuse crate::x;\n")}) ==
        Shown{"tests/x_test.rs & src/x.rs"});
  CHECK(beside_in({part, renamed("tests/part_test.rs", "src other\n")}) == Shown{});
}

TEST_CASE("only a test, and only one whose text stayed, goes with the file it names") {
  const Written part = rewritten("src/part.rs", "", "fn run() {}\n");
  CHECK(beside_in({part, renamed("src/other.rs", "part\n")}) == Shown{});
  CHECK(beside_in({part, rewritten("tests/other.rs", "part\n", "part\nmore\n")}) == Shown{});
}
}
