#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
std::string text(int at, std::string_view last) {
  std::string lines{};
  for (int line = 0; line < 9; ++line) {
    lines += "file " + std::to_string(at) + " line " + std::to_string(line) + "\n";
  }
  return lines + std::string(last);
}

std::string name(std::string_view folder, int at) {
  return std::string(folder) + std::to_string(at) + ".txt";
}

Folder moved_files(int count) {
  Folder repo = fixture("states/basic");
  for (int at = 0; at < count; ++at) {
    write_file(repo.path() + "/" + name("many/a", at), text(at, "end\n"));
  }
  CHECK(run_git(repo.path(), {"add", "-A"}).status == 0);
  CHECK(run_git(repo.path(), {"commit", "-q", "-m", "many"}).status == 0);
  for (int at = 0; at < count; ++at) {
    remove_file(repo.path() + "/" + name("many/a", at));
    write_file(repo.path() + "/" + name("moved/b", at), text(at, "END\n"));
  }
  return repo;
}

std::vector<std::string> files_in(const Folder& folder) {
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change = read_change(repo).value_or(Uncommitted{});
  std::vector<std::string> found{};
  for (const FileDiff& file : parse_diff(change.diff).value_or(std::vector<FileDiff>{})) {
    found.push_back(file.old_path + "|" + file.new_path);
  }
  std::ranges::sort(found);
  return found;
}
}

TEST_CASE("renames are found among 1000 deleted and 1000 new files") {
  const Folder repo = moved_files(1000);
  std::vector<std::string> want{};
  for (int at = 0; at < 1000; ++at) {
    want.push_back(name("many/a", at) + "|" + name("moved/b", at));
  }
  std::ranges::sort(want);
  CHECK(files_in(repo) == want);
}

TEST_CASE("renames are not looked for among more than 1000 deleted and 1000 new files") {
  const Folder repo = moved_files(1001);
  std::vector<std::string> want{};
  for (int at = 0; at < 1001; ++at) {
    want.push_back(name("many/a", at) + "|" + name("many/a", at));
    want.push_back(name("moved/b", at) + "|" + name("moved/b", at));
  }
  std::ranges::sort(want);
  CHECK(files_in(repo) == want);
}
}
