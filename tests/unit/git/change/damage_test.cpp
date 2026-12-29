#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change/cobra.hpp"
#include "git/git.hpp"

namespace pickygit {
namespace {
const std::string go_mod_id = "4a6fda792ebfe253b37b208e110b79ab78c5bc49";
const std::string failed = "git cat-file failed: unexpected answer: ";

std::string number_bytes(std::uint32_t number, std::size_t count) {
  std::string bytes{};
  for (std::size_t at = 0; at < count; ++at) {
    bytes += static_cast<char>((number >> (8 * at)) & 0xFFU);
  }
  return bytes;
}

std::string zlib_stored(const std::string& text) {
  std::uint32_t low = 1;
  std::uint32_t high = 0;
  for (const char letter : text) {
    const std::uint32_t byte = static_cast<unsigned char>(letter);
    low = (low + byte) % 65521;
    high = (high + low) % 65521;
  }
  const std::uint32_t size = static_cast<std::uint32_t>(text.size());
  const std::string sum = number_bytes((high << 16) | low, 4);
  return "\x78\x01\x01" + number_bytes(size, 2) + number_bytes(~size, 2) + text +
         std::string(sum.rbegin(), sum.rend());
}

std::string damaged(const Folder& repo, const std::string& text, const std::string& size) {
  const std::string id =
      run_git(repo.path(), {"hash-object", "-w", "--stdin"}, text).out.substr(0, 40);
  const std::string file = repo.path() + "/.git/objects/" + id.substr(0, 2) + "/" + id.substr(2);
  REQUIRE(path_exists(file));
  set_read_only(file, false);
  write_file(file, zlib_stored("blob " + size + '\0' + text));
  return id;
}

std::string lines(std::string_view line, int count) {
  std::string text{};
  for (int at = 0; at < count; ++at) {
    text += line;
  }
  return text;
}
}

TEST_CASE("a damaged object outside the change stops the plan with git's line for it") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string text = lines("kept as it is\n", 20);
  write_file(repo.path() + "/kept.txt", text);
  CHECK(run_git(repo.path(), {"add", "kept.txt"}).status == 0);
  CHECK(run_git(repo.path(), {"commit", "-q", "-m", "keep"}).status == 0);
  CHECK(plan_uncommitted(repo.path()));
  remove_file(repo.path() + "/.git/pickygit/ops.jsonl");
  for (const std::string size : {"99999", "285", "100"}) {
    CAPTURE(size);
    const std::string id = damaged(repo, text, size);
    CHECK(usage_error(plan_uncommitted(repo.path())) == failed + id + " blob " + size);
  }
}

TEST_CASE("a damaged object of the change stops the plan with git's line for it") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string text = lines("new in this change\n", 1000);
  write_file(repo.path() + "/new.txt", text);
  const std::string id = damaged(repo, text, "99999");
  CHECK(usage_error(plan_uncommitted(repo.path())) == failed + id + " blob 99999");
  damaged(repo, text, "100");
  CHECK(usage_error(plan_uncommitted(repo.path())) ==
        "git diff failed: error: corrupt loose object '" + id + "'");
}

TEST_CASE("an object whose header gives a wrong size fails the exchange wherever it is asked for") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Git git = git_in(repo.path());
  const std::string good = go_mod_id + "\n";
  const std::string whole = go_mod_id + " blob 194\n" + cobra_go_mod + "\n";
  const std::vector<std::string> batch{"cat-file", "--batch"};
  CHECK(git.exchange(batch, {good, good}, Answer::object) ==
        std::vector<std::string>{whole, whole});
  const std::string text = lines("words\n", 50);
  const std::vector<std::pair<std::string, std::string>> shifted{
      {"5", "words"}, {"299", ""}, {"350", "module github.com/spf13/cobra"}};
  for (const auto& [size, next] : shifted) {
    CAPTURE(size);
    const std::string id = damaged(repo, text, size);
    const std::string line = failed + id + " blob " + size;
    CHECK(usage_error(git.exchange(batch, {id + "\n"}, Answer::object)) == line);
    CHECK(usage_error(git.exchange(batch, {good, id + "\n"}, Answer::object)) == line);
    CHECK(usage_error(git.exchange(batch, {id + "\n", good}, Answer::object)) == failed + next);
  }
  for (const std::string size : {"0", "100", "301", "99999", "9223372036854775807",
                                 "18446744073709551613", "18446744073709551614"}) {
    CAPTURE(size);
    const std::string id = damaged(repo, text, size);
    const std::string line = failed + id + " blob " + size;
    CHECK(usage_error(git.exchange(batch, {id + "\n"}, Answer::object)) == line);
    CHECK(usage_error(git.exchange(batch, {good, id + "\n"}, Answer::object)) == line);
    CHECK(usage_error(git.exchange(batch, {id + "\n", good}, Answer::object)) == line);
  }
}
}
