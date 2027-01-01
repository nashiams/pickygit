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
#include "core/plan/problems.hpp"

namespace pickygit {
namespace {
std::vector<ChangedFile> folders(bool a_used, bool b_used) {
  Change a1 = Change("a/1.py").hunk(1, 1, {"+green red"}).uses({"b/1.py"});
  Change b2 = Change("b/2.py").hunk(1, 1, {"-cat cow", "+dog"}).uses({"a/2.py"});
  if (a_used) {
    a1.used({"z/z.py", "b/1.py"});
  }
  if (b_used) {
    b2.used({"z/z.py", "a/2.py"});
  }
  return {b2, Change("b/1.py").hunk(1, 1, {"+cat dog"}), a1,
          Change("a/2.py").hunk(1, 1, {" ignored", "+blue green", "-red"})};
}

std::vector<ChangedFile> spelled(const std::vector<std::string>& a_old, const std::string& b_old) {
  Change a1 = Change("a/1.py").hunk(1, 1, {"+green red"}).uses({"b/1.py"});
  for (const std::string& old : a_old) {
    a1.used_tails({old});
  }
  std::vector<ChangedFile> files = folders(false, false);
  files[2] = a1;
  files[0] = Change("b/2.py").hunk(1, 1, {"-cat cow", "+dog"}).uses({"a/2.py"}).used_tails({b_old});
  return files;
}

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
  const std::vector<ChangedFile> apart{
      Change("lib/code.py").hunk(1, 1, {"+parse_header"}),
      Change("tests/test_code.py").uses({"lib/code.py"}).hunk(1, 1, {"+check_banner"})};
  CHECK(shown(apart) == Shown{"lib/code.py", "tests/test_code.py"});
  const std::vector<ChangedFile> renamed{
      Change("lib/code.py").hunk(1, 1, {"+parse_header"}),
      Change("tests/test_code.py").from("tests/test_old.py").uses({"lib/code.py"})};
  CHECK(shown(renamed) == Shown{"lib/code.py tests/test_code.py"});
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

TEST_CASE("groups that the change's new imports tie in a loop become one commit") {
  const std::vector<ChangedFile> files = folders(false, false);
  CHECK(shown(files) == Shown{"a/1.py a/2.py b/1.py b/2.py"});
}

TEST_CASE("an import spelled anew ties a loop only through a file no old import reached") {
  CHECK(shown(spelled({"b/1.py"}, "a/2.py")) == Shown{"a/1.py a/2.py", "b/1.py b/2.py"});
  CHECK(shown(spelled({"a/2.py", "b/1.py"}, "a/2.py")) == Shown{"a/1.py a/2.py", "b/1.py b/2.py"});
  CHECK(shown(spelled({"a/2.py"}, "b/1.py")) == Shown{"a/1.py a/2.py b/1.py b/2.py"});
}

TEST_CASE("an import of a file the change adds is new, though an old import named it") {
  CHECK(shown({Change("m.py").uses({"n.py"}).used({"n.py"}),
               Change("n.py").old_mode("").uses({"m.py"})}) == Shown{"m.py n.py"});
}

TEST_CASE("an import that reaches the files an old import reached ties no loop") {
  CHECK(shown({Change("a/u.py").tails({"u.py"}).used_tails({"u.py"}),
               Change("b/u.py").tails({"u.py"}).used_tails({"u.py"}), Change("c.py")}) ==
        Shown{"a/u.py", "b/u.py", "c.py"});
}

TEST_CASE("an old import that would close a loop does not order the commits") {
  const std::vector<ChangedFile> old_back = folders(false, true);
  CHECK(shown(old_back) == Shown{"b/1.py b/2.py", "a/1.py a/2.py"});
  CHECK(problems_of(old_back, plan(old_back)) == Problems{});
  const std::vector<ChangedFile> old_forth = folders(true, false);
  CHECK(shown(old_forth) == Shown{"a/1.py a/2.py", "b/1.py b/2.py"});
  CHECK(problems_of(old_forth, plan(old_forth)) == Problems{});
  const std::vector<ChangedFile> both_old = folders(true, true);
  CHECK(shown(both_old) == Shown{"a/1.py a/2.py", "b/1.py b/2.py"});
  CHECK(problems_of(both_old, plan(both_old)) == Problems{});
}

TEST_CASE("an old import that would close a loop is no problem, with a file left out") {
  std::vector<ChangedFile> files = folders(false, true);
  files.insert(files.begin(), Change("c/left.py").hunk(1, 1, {"+alone"}));
  Plan planned = placed({0, 0, 0, 1, 1});
  CHECK(problems_of(files, planned) == Problems{});
  planned.spots[0] = {Spot{.held = Held::left_out}};
  CHECK(problems_of(files, planned) == Problems{.left_out_ids = {"c/left.py:1"}});
}

TEST_CASE("an old import into a file joined by its folder and words closes a loop too") {
  CHECK(shown({Change("a/code.py").hunk(1, 1, {"+rare_word"}).uses({"b/x.py"}),
               Change("b/x.py").hunk(1, 1, {"+other"}).uses({"c/img.png"}).used({"c/img.png"}),
               Change("c/notes.txt").code(false).hunk(1, 1, {"+rare_word"}),
               Change("c/img.png").code(false).binary(true)}) ==
        Shown{"b/x.py", "a/code.py c/img.png c/notes.txt"});
  CHECK(shown({Change("a/code.py").hunk(1, 1, {"+rare_word"}).uses({"b/x.py"}),
               Change("b/x.py").hunk(1, 1, {"+other"}).uses({"c/notes.txt"}).used({"c/notes.txt"}),
               Change("c/img.png").code(false).binary(true),
               Change("c/notes.txt").code(false).hunk(1, 1, {"+rare_word"})}) ==
        Shown{"b/x.py", "a/code.py c/img.png c/notes.txt"});
}

TEST_CASE("an old import that closes no loop still orders the commits") {
  CHECK(shown({Change("m.py").hunk(1, 1).uses({"n.py"}).used({"n.py"}),
               Change("n.py").hunk(1, 1)}) == Shown{"n.py", "m.py"});
}
}
