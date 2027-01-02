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
std::string numbered(const std::string& stem, std::size_t count) {
  std::string text = "+";
  for (const std::size_t at : std::views::iota(std::size_t{}, count)) {
    text += " " + stem + std::to_string(at);
  }
  return text;
}

Shown beside(std::vector<std::string> one, std::vector<std::string> other) {
  one.insert(one.end(), {" kept", numbered("only_here", 20)});
  other.insert(other.end(), {" kept", numbered("only_there", 20)});
  return shown({Change("a/x.py").hunk(1, 1, one), Change("b/y.py").hunk(1, 1, other)});
}

Shown among(std::size_t files, const ChangedFile& one, const ChangedFile& other) {
  std::vector<ChangedFile> changed{one, other};
  for (const std::size_t at : std::views::iota(changed.size(), files)) {
    const std::string name = std::to_string(at);
    changed.push_back(Change("z" + name + "/z.py").hunk(1, 1, {"+alone" + name}));
  }
  Shown commits = shown(changed, plan(changed, std::vector<std::string>{"other text"}));
  std::erase_if(commits, [](const std::string& commit) { return commit.starts_with('z'); });
  return commits;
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

TEST_CASE("a file with a large change shares no words with another") {
  const auto shared = [](bool large) {
    return shown(
        {Change("tools/dump.cpp").hunk(1, 1, {"+tokenizer_state parse_header"}),
         Change("web/data.js").hunk(1, 1, {"+tokenizer_state parse_header"}).large(large)});
  };
  CHECK(shared(false).size() == 1);
  CHECK(shared(true).size() == 2);
}

TEST_CASE("files that share rare changed words become one commit") {
  const std::vector<ChangedFile> files{
      Change("tools/dump.cpp").hunk(1, 1, {"+tokenizer_state parse_header"}),
      Change("docs/notes.md").hunk(1, 1, {"+unrelated plain text"}),
      Change("lib/parse.cpp").hunk(4, 4, {"-tokenizer_state", "-parse_header"})};
  CHECK(shown(files) == Shown{"docs/notes.md", "lib/parse.cpp tools/dump.cpp"});
}

TEST_CASE("files that carry the same edit become one commit, though nothing else ties them") {
  const Shown together{"a/x.py b/y.py"};
  CHECK(beside({"-old_call()", "+new_call()"}, {"-old_call()", "+new_call()"}) == together);
  CHECK(beside({"-old_call()", "+new_call()"},
               {"-old_call()", "\\ No newline at end of file", "+new_call()"}) == together);
  const Shown apart{"a/x.py", "b/y.py"};
  CHECK(beside({"-old_call()", "+new_call()"}, {"-new_call()", "+old_call()"}) == apart);
  CHECK(beside({"-old_call()", "+new_call()"}, {"-old_call()"}) == apart);
  CHECK(beside({"+new_call()"}, {"-new_call()"}) == apart);
}

TEST_CASE("the same edit joins files even when its words are common") {
  std::vector<std::string> sample(32, "other text");
  std::fill_n(sample.begin(), 3, "old_call new_call");
  const std::vector<ChangedFile> files{Change("a/x.py").hunk(1, 1, {"-old_call()", "+new_call()"}),
                                       Change("b/y.py").hunk(1, 1, {"-old_call()", "+new_call()"})};
  CHECK(shown(files, plan(files, sample)) == Shown{"a/x.py b/y.py"});
}

TEST_CASE("in a change of 8 files two of them join with less in common than in one of 7") {
  const ChangedFile one =
      Change("a/x.py").hunk(1, 1, {numbered("shared", 3), numbered("only_here", 17)});
  const ChangedFile other =
      Change("b/y.py").hunk(1, 1, {numbered("shared", 3), numbered("only_there", 17)});
  CHECK(among(7, one, other) == Shown{"a/x.py", "b/y.py"});
  CHECK(among(8, one, other) == Shown{"a/x.py b/y.py"});
}

TEST_CASE("in a change of 32 files the files of one folder join, in one of 31 they need more") {
  const ChangedFile one = Change("lib/x.py").hunk(1, 1, {"+only_here"});
  const ChangedFile other = Change("lib/y.py").hunk(1, 1, {"+only_there"});
  CHECK(among(31, one, other) == Shown{"lib/x.py", "lib/y.py"});
  CHECK(among(32, one, other) == Shown{"lib/x.py lib/y.py"});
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
      Change("a/one.png").binary(true).hunk(1, 1, {"+pointer_words oid_value"}),
      Change("b/two.lnk").link(true).hunk(1, 1, {"+pointer_words oid_value"}),
      Change("c/three.txt").hunk(1, 1, {"+pointer_words oid_value"}),
      Change("d/four.txt").hunk(1, 1, {"+pointer_words oid_value"})};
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
    for (const std::uint32_t own : std::views::iota(0U, 10U)) {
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
