#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/group/group.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
using Strings = std::vector<std::string>;

std::string commit(const std::string& message, const std::string& files) {
  return "commit refs/heads/main\ncommitter Pickygit <pickygit@example.com> 1700000000 +0000\n"
         "data " +
         std::to_string(message.size()) + "\n" + message + "\n" + files + "\n";
}

std::string blob(const std::string& path, const std::string& text) {
  return "M 100644 inline " + path + "\ndata " + std::to_string(text.size()) + "\n" + text + "\n";
}

using Places = std::vector<std::size_t>;

Sample sample_in(const std::string& stream) {
  const Folder folder = fixture_from(stream);
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Result<Sample> sample = read_change(repo).and_then(
      [&repo](const Uncommitted& change) { return read_sample(repo, change); });
  REQUIRE(sample);
  return *sample;
}
}

TEST_CASE("the base sample is the path and the text of each blob in the base tree, in path order") {
  const std::string base = commit("base", blob("b.txt", "bee\n") + blob("a/z.txt", "zed\n") +
                                              "M 160000 " + std::string(40, '1') + " sub\n");
  const Sample sample = sample_in(base + commit("next", blob("c.txt", "new\n")));
  CHECK(sample.paths == Strings{"a/z.txt", "b.txt"});
  CHECK(sample.picked == Places{0, 1});
  CHECK(sample.texts == Strings{"zed\n", "bee\n"});
}

TEST_CASE("a base blob over 1 MiB stays out of the base sample") {
  const std::string mib(std::size_t{1} << 20, 'm');
  const std::string base =
      commit("base", blob("a.txt", mib + "m") + blob("b.txt", "bee\n") + blob("c.txt", mib));
  const Sample sample = sample_in(base + commit("next", blob("d.txt", "new\n")));
  Places sizes;
  for (const std::string& text : sample.texts) {
    sizes.push_back(text.size());
  }
  CHECK(sizes == Places{4, mib.size()});
  CHECK(sample.paths == Strings{"a.txt", "b.txt", "c.txt"});
  CHECK(sample.picked == Places{1, 2});
}

TEST_CASE("a change with no base commit has an empty base sample") {
  const Sample sample = sample_in(commit("first", blob("c.txt", "new\n")));
  CHECK(sample.paths == Strings{});
  CHECK(sample.picked == Places{});
  CHECK(sample.texts == Strings{});
}

TEST_CASE("past 256 blobs the base sample takes 256 of them") {
  std::string files;
  Strings want;
  for (std::size_t at = 100; at < 357; ++at) {
    files += blob(std::to_string(at) + ".txt", std::to_string(at));
    want.push_back(std::to_string(at));
  }
  want.pop_back();
  const Sample sample = sample_in(commit("base", files) + commit("next", blob("c.txt", "new\n")));
  CHECK(sample.paths.size() == 257);
  CHECK(sample.texts == want);
}

TEST_CASE("a base that git cannot list gives git's error") {
  const Folder folder = fixture_from(commit("first", blob("c.txt", "new\n")));
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change{.base = std::string(40, 'f'), .tree = {}, .diff = {}, .branch = {}};
  CHECK(usage_error(read_sample(repo, change)) == "git ls-tree failed: fatal: not a tree object");
}

TEST_CASE("a blob that is gone by the time it is read is an empty text in the base sample" *
          doctest::skip(!posix())) {
  const Folder folder = fixture_from(commit("base", blob("a.txt", "") + blob("b.txt", "bee\n")) +
                                     commit("next", blob("c.txt", "new\n")));
  const Folder fake = temp_folder();
  const Git git = git_in(folder.path());
  const std::string script = fake.path() + "/git";
  make_script(script,
              "#!/bin/sh\ncase \" $* \" in *\" --batch \"*)\n  read empty; read bee\n"
              "  echo \"$empty blob 0\"; echo; echo \"$bee missing\"; exit 0 ;;\nesac\nexec '" +
                  git.program + "' \"$@\"\n");
  const std::string base = run_git(folder.path(), {"rev-parse", "main"}).out.substr(0, 40);
  const Repo repo = find_repo(Git{script, folder.path()}).value_or(Repo{});
  const Result<Sample> sample = read_sample(repo, Uncommitted{.base = base});
  REQUIRE(sample);
  CHECK(sample->texts == Strings{"", ""});
}
}
