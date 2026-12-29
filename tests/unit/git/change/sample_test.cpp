#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
using Texts = std::vector<std::string>;

std::string commit(const std::string& message, const std::string& files) {
  return "commit refs/heads/main\ncommitter Pickygit <pickygit@example.com> 1700000000 +0000\n"
         "data " +
         std::to_string(message.size()) + "\n" + message + "\n" + files + "\n";
}

std::string blob(const std::string& path, const std::string& text) {
  return "M 100644 inline " + path + "\ndata " + std::to_string(text.size()) + "\n" + text + "\n";
}

Texts sample_in(const std::string& stream) {
  const Folder folder = fixture_from(stream);
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Result<Texts> sample = read_change(repo).and_then(
      [&repo](const Uncommitted& change) { return read_sample(repo, change); });
  REQUIRE(sample);
  return *sample;
}
}

TEST_CASE("the base sample is the text of each blob in the base tree, in path order") {
  const std::string base = commit("base", blob("b.txt", "bee\n") + blob("a/z.txt", "zed\n") +
                                              "M 160000 " + std::string(40, '1') + " sub\n");
  CHECK(sample_in(base + commit("next", blob("c.txt", "new\n"))) == Texts{"zed\n", "bee\n"});
}

TEST_CASE("a base blob over 1 MiB stays out of the base sample") {
  const std::string mib(std::size_t{1} << 20, 'm');
  const std::string base =
      commit("base", blob("a.txt", mib + "m") + blob("b.txt", "bee\n") + blob("c.txt", mib));
  std::vector<std::size_t> sizes;
  for (const std::string& text : sample_in(base + commit("next", blob("d.txt", "new\n")))) {
    sizes.push_back(text.size());
  }
  CHECK(sizes == std::vector<std::size_t>{4, mib.size()});
}

TEST_CASE("a change with no base commit has an empty base sample") {
  CHECK(sample_in(commit("first", blob("c.txt", "new\n"))) == Texts{});
}

TEST_CASE("past 256 blobs the base sample takes 256 of them") {
  std::string files;
  Texts want;
  for (std::size_t at = 100; at < 357; ++at) {
    files += blob(std::to_string(at) + ".txt", std::to_string(at));
    want.push_back(std::to_string(at));
  }
  want.pop_back();
  CHECK(sample_in(commit("base", files) + commit("next", blob("c.txt", "new\n"))) == want);
}

TEST_CASE("a base that git cannot list gives git's error") {
  const Folder folder = fixture_from(commit("first", blob("c.txt", "new\n")));
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change{.base = std::string(40, 'f'), .tree = {}, .diff = {}, .branch = {}};
  CHECK(usage_error(read_sample(repo, change)) == "git ls-tree failed: fatal: not a tree object");
}
}
