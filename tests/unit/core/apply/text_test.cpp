#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "changes.hpp"
#include "core/apply/scripts.hpp"
#include "core/apply/text.hpp"
#include "core/diff/diff.hpp"
#include "corpus.hpp"
#include "fixture.hpp"

namespace pickygit {
namespace {
using In = std::vector<bool>;

std::size_t changed_in(const std::vector<Hunk>& hunks) {
  std::size_t count = 0;
  for (const Hunk& hunk : hunks) {
    for (const std::string& line : hunk.lines) {
      count += line.starts_with('+') || line.starts_with('-') ? 1U : 0U;
    }
  }
  return count;
}

std::vector<std::string> blobs(const std::string& repo, const std::vector<std::string>& ids) {
  std::string asked;
  for (const std::string& id : ids) {
    asked += id + "\n";
  }
  const Ran ran = run_git(corpus_folder() + "/" + repo + ".git", {"cat-file", "--batch"}, asked);
  std::string_view rest = ran.out;
  std::vector<std::string> found;
  for (const std::string& id : ids) {
    CAPTURE(id);
    const std::string head = id + " blob ";
    REQUIRE(rest.starts_with(head));
    const std::size_t end = rest.find('\n');
    const std::size_t size = std::stoul(std::string(rest.substr(head.size(), end - head.size())));
    found.emplace_back(rest.substr(end + 1, size));
    rest.remove_prefix(end + size + 2);
  }
  return found;
}

const std::vector<Hunk> two_hunks{hunk(2, 3, 2, 3, {" b", "-c", "+C", " d"}),
                                  hunk(6, 1, 6, 2, {"-f", "+F", "+G"})};
}

TEST_CASE("only the lines that are in show, each at its own place") {
  const std::string old_text = "a\nb\nc\nd\ne\nf\ng\n";
  const auto with = [&old_text](const In& in) { return text_with(old_text, two_hunks, in); };
  CHECK(with({false, false, false, false, false}) == old_text);
  CHECK(with({true, false, false, false, false}) == "a\nb\nd\ne\nf\ng\n");
  CHECK(with({false, true, false, false, false}) == "a\nb\nc\nC\nd\ne\nf\ng\n");
  CHECK(with({false, false, true, false, true}) == "a\nb\nc\nd\ne\nG\ng\n");
  CHECK(with({true, true, true, true, true}) == "a\nb\nC\nd\ne\nF\nG\ng\n");
}

TEST_CASE("a hunk that holds no old line goes in after the line it names") {
  const std::vector<Hunk> added{hunk(0, 0, 1, 1, {"+top"}), hunk(2, 0, 4, 1, {"+mid"}),
                                hunk(3, 0, 6, 1, {"+end"})};
  CHECK(text_with("a\nb\nc\n", added, {true, false, false}) == "top\na\nb\nc\n");
  CHECK(text_with("a\nb\nc\n", added, {false, true, false}) == "a\nb\nmid\nc\n");
  CHECK(text_with("a\nb\nc\n", added, {false, false, true}) == "a\nb\nc\nend\n");
  CHECK(text_with("a\nb\nc\n", added, {true, true, true}) == "top\na\nb\nmid\nc\nend\n");
}

TEST_CASE("a last line without a newline gets one only when a line follows it") {
  const std::string mark = "\\ No newline at end of file";
  const std::vector<Hunk> longer{hunk(1, 2, 1, 3, {" a", "-b", mark, "+b", "+c", mark})};
  const auto grown = [&longer](const In& in) { return text_with("a\nb", longer, in); };
  CHECK(grown({false, false, false}) == "a\nb");
  CHECK(grown({true, false, false}) == "a\n");
  CHECK(grown({false, true, false}) == "a\nb\nb\n");
  CHECK(grown({false, false, true}) == "a\nb\nc");
  CHECK(grown({true, true, false}) == "a\nb\n");
  CHECK(grown({true, true, true}) == "a\nb\nc");
  const std::vector<Hunk> above{hunk(1, 2, 1, 3, {"+top", " a", " b", mark})};
  CHECK(text_with("a\nb", above, {true}) == "top\na\nb");
  const std::vector<Hunk> far{hunk(1, 1, 1, 1, {"-a", "+A"})};
  CHECK(text_with("a\nb\nc\nd\ne", far, {true, true}) == "A\nb\nc\nd\ne");
}

TEST_CASE("lines that look the same but end in other bytes are told apart") {
  const std::vector<Hunk> ends{hunk(1, 2, 1, 2, {"-a", "-b\r", "+a\r", "+b"})};
  CHECK(text_with("a\nb\r\n", ends, {false, false, false, false}) == "a\nb\r\n");
  CHECK(text_with("a\nb\r\n", ends, {true, false, true, false}) == "b\r\na\r\n");
  CHECK(text_with("a\nb\r\n", ends, {true, true, true, true}) == "a\r\nb\n");
}

TEST_CASE("a new file grows from nothing and a deleted one shrinks to nothing") {
  const std::vector<Hunk> created{hunk(0, 0, 1, 2, {"+a", "+b"})};
  CHECK(text_with("", created, {false, false}).empty());
  CHECK(text_with("", created, {false, true}) == "b\n");
  CHECK(text_with("", created, {true, true}) == "a\nb\n");
  const std::vector<Hunk> removed{hunk(1, 2, 0, 0, {"-a", "-b"})};
  CHECK(text_with("a\nb\n", removed, {false, true}) == "a\n");
  CHECK(text_with("a\nb\n", removed, {true, true}).empty());
}

TEST_CASE("any lines of a random change give the text that holds just those") {
  Chance chance{.random = std::mt19937(3)};
  std::size_t open = 0;
  for (std::uint32_t round = 0; round < 3000; ++round) {
    CAPTURE(round);
    const Script script = random_script(chance, round % 8 == 0   ? "+"
                                                : round % 8 == 1 ? "-"
                                                                 : "    +-");
    const std::vector<Hunk> hunks = hunks_of(script, chance.below(4));
    In in;
    for (std::size_t at = 0; at < changes_in(script); ++at) {
      in.push_back(chance.one_in(2));
    }
    const std::string old_text = text_of(script, In(in.size(), false));
    const std::string expected = text_of(script, in);
    REQUIRE(text_with(old_text, hunks, in) == expected);
    REQUIRE(text_with(old_text, hunks, In(in.size(), true)) ==
            text_of(script, In(in.size(), true)));
    open += expected.empty() || expected.ends_with('\n') ? 0U : 1U;
  }
  CHECK(open > 300);
}

TEST_CASE("each file of a real change is the old text with no line in, the new one with all") {
  const std::vector<std::pair<std::string, std::string>> changes{
      {"cobra", "db3ddb5cf4..c8289c1030"}, {"hono", "a3dfe0f87a..ca6f365110"}};
  std::size_t open = 0;
  for (const auto& [repo, range] : changes) {
    CAPTURE(repo);
    std::vector<FileDiff> files = real_diff(repo, range, {});
    std::erase_if(files, [](const FileDiff& diff) {
      return diff.hunks.empty() || diff.old_mode.empty() || diff.new_mode.empty() ||
             is_link(diff.old_mode) || is_link(diff.new_mode);
    });
    std::vector<std::string> ids;
    for (const FileDiff& diff : files) {
      ids.push_back(diff.old_id);
      ids.push_back(diff.new_id);
    }
    const std::vector<std::string> texts = blobs(repo, ids);
    REQUIRE(texts.size() > 10);
    for (std::size_t at = 0; at < files.size(); ++at) {
      CAPTURE(files[at].new_path);
      const std::vector<Hunk>& hunks = files[at].hunks;
      const std::string& old_text = texts[2 * at];
      CHECK(text_with(old_text, hunks, In(changed_in(hunks), false)) == old_text);
      CHECK(text_with(old_text, hunks, In(changed_in(hunks), true)) == texts[2 * at + 1]);
      open += old_text.ends_with('\n') ? 0U : 1U;
    }
  }
  CHECK(open > 0);
}
}
