#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/group/group.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
Shown bumped(std::size_t sampled, std::size_t holding) {
  std::vector<std::string> sample(sampled, "other text");
  std::fill_n(sample.begin(), holding, "version text");
  const std::vector<ChangedFile> files{
      Change("a/x.py").hunk(1, 1, {"-version = 1", "+version = 2"}),
      Change("b/y.py").hunk(1, 1, {"-version = 4", "+version = 5"})};
  return shown(files, plan(files, sample));
}
}

TEST_CASE("files that share rare changed words become one commit") {
  const std::vector<ChangedFile> files{
      Change("tools/dump.cpp").hunk(1, 1, {"+tokenizer_state parse_header"}),
      Change("docs/notes.md").hunk(1, 1, {"+unrelated plain text"}),
      Change("lib/parse.cpp").hunk(4, 4, {"-tokenizer_state", "-parse_header"})};
  CHECK(shown(files) == Shown{"docs/notes.md", "lib/parse.cpp tools/dump.cpp"});
}

TEST_CASE("a word held by more than one in sixteen sampled files is common and joins nothing") {
  CHECK(bumped(32, 3) == Shown{"a/x.py", "b/y.py"});
  CHECK(bumped(32, 2) == Shown{"a/x.py b/y.py"});
}

TEST_CASE("no word is common in a sample where one in sixteen files is fewer than two") {
  CHECK(bumped(31, 3) == Shown{"a/x.py b/y.py"});
}

TEST_CASE("binary files, git lfs pointers too, and links join nothing by their words") {
  const std::vector<ChangedFile> files{
      Change("a/one.png").code(false).binary(true).hunk(1, 1, {"+pointer_words oid_value"}),
      Change("b/two.lnk").code(false).link(true).hunk(1, 1, {"+pointer_words oid_value"}),
      Change("c/three.txt").code(false).hunk(1, 1, {"+pointer_words oid_value"}),
      Change("d/four.txt").code(false).hunk(1, 1, {"+pointer_words oid_value"})};
  CHECK(shown(files) == Shown{"mechanical: a/one.png", "b/two.lnk", "c/three.txt d/four.txt"});
}

TEST_CASE("a test file joins the code it shares rare words with") {
  const std::vector<ChangedFile> files{
      Change("lib/code.py").hunk(1, 1, {"+shared_name other_word"}),
      Change("tests/test_other.py").hunk(1, 1, {"+shared_name other_word"})};
  CHECK(shown(files) == Shown{"lib/code.py tests/test_other.py"});
}

TEST_CASE("a test with changed lines joins the code it imports only by shared rare words") {
  CHECK(shown({Change("lib/code.py").hunk(1, 1, {"+parse_header"}),
               Change("tests/test_code.py").uses({"lib/code.py"}).hunk(1, 1, {"+check_banner"})}) ==
        Shown{"lib/code.py", "tests/test_code.py"});
}

TEST_CASE("files with no changed lines take no place in the windows that pick pairs") {
  std::vector<ChangedFile> files{Change("f/a.x").hunk(1, 1, {"+shared"})};
  for (const std::uint32_t at : std::views::iota(0U, 8U)) {
    files.push_back(Change("f/b" + std::to_string(at) + ".x"));
  }
  for (const std::uint32_t at : std::views::iota(0U, 8U)) {
    std::string line = "+shared";
    for (const std::uint32_t own : std::views::iota(0U, 6U)) {
      line += " own" + std::to_string(at) + std::to_string(own);
    }
    files.push_back(Change("f/h" + std::to_string(at) + "/1.x").hunk(1, 1, {line}));
  }
  files.push_back(Change("f/z.x").hunk(1, 1, {"+shared"}));
  std::vector<std::uint32_t> leaders(files.size());
  std::iota(leaders.begin(), leaders.end(), std::uint32_t{});
  leaders.back() = 0;
  CHECK(content_groups(files, changed_words(files, {})) == leaders);
}

TEST_CASE("when two files score alike with a third, the first by path joins it") {
  const std::vector<ChangedFile> files{
      Change("c/f.cpp").hunk(1, 1, {"+shared_two third_only"}),
      Change("b/f.cpp").hunk(1, 1, {"+shared_one second_only"}),
      Change("a/f.cpp").hunk(1, 1, {"+shared_one shared_two first_only"})};
  CHECK(shown(files) == Shown{"a/f.cpp b/f.cpp", "c/f.cpp"});
}

TEST_CASE("a word that most base files hold does not join files") {
  const std::vector<ChangedFile> files{Change("lib/one.cpp").hunk(1, 1, {"+shared_word only_one"}),
                                       Change("src/two.cpp").hunk(1, 1, {"+shared_word only_two"})};
  CHECK(shown(files) == Shown{"lib/one.cpp src/two.cpp"});
  const std::vector<std::string> sample(20, "shared_word");
  CHECK(shown(files, plan(files, sample)) == Shown{"lib/one.cpp", "src/two.cpp"});
}

TEST_CASE("groups whose files wait for each other in a loop become one commit") {
  const Change one = Change("a/1.py").hunk(1, 1, {"+green red"}).uses({"b/1.py"});
  const Change two = Change("a/2.py").hunk(1, 1, {" ignored", "+blue green", "-red"});
  const Change three = Change("b/1.py").hunk(1, 1, {"+cat dog"});
  const Change four = Change("b/2.py").hunk(1, 1, {"-cat cow", "+dog"});
  CHECK(shown({one, two, three, four}) == Shown{"b/1.py b/2.py", "a/1.py a/2.py"});
  CHECK(shown({one, two, three, Change(four).uses({"a/2.py"})}) ==
        Shown{"a/1.py a/2.py b/1.py b/2.py"});
}
}
