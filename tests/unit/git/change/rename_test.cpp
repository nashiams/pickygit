#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/env.hpp"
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
  Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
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
  const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
  const std::vector<FileText> texts =
      read_files(repo, change, files).value_or(std::vector<FileText>{});
  std::vector<std::string> found{};
  for (std::size_t at = 0; at < files.size() && at < texts.size(); ++at) {
    found.push_back(files[at].old_path + "|" + files[at].new_path + "|" + texts[at].old_text + "|" +
                    texts[at].new_text);
  }
  std::ranges::sort(found);
  return found;
}
}

TEST_CASE("renames are found among 1000 deleted and 1000 new files") {
  const Folder repo = moved_files(1000);
  std::vector<std::string> want{};
  for (int at = 0; at < 1000; ++at) {
    want.push_back(name("many/a", at) + "|" + name("moved/b", at) + "|" + text(at, "end\n") + "|" +
                   text(at, "END\n"));
  }
  std::ranges::sort(want);
  CHECK(files_in(repo) == want);
}

TEST_CASE("renames are not looked for among more than 1000 deleted and 1000 new files" *
          doctest::timeout(120)) {
  const Folder repo = moved_files(1001);
  CHECK(run_git(repo.path(), {"repack", "-a", "-d", "-q"}).status == 0);
  CHECK(set_variable("GIT_TRACE_PACK_ACCESS", "1"));
  std::vector<std::string> want{};
  for (int at = 0; at < 1001; ++at) {
    want.push_back(name("many/a", at) + "|" + name("many/a", at) + "|" + text(at, "end\n") + "|");
    want.push_back(name("moved/b", at) + "|" + name("moved/b", at) + "||" + text(at, "END\n"));
  }
  std::ranges::sort(want);
  CHECK(files_in(repo) == want);
  CHECK(remove_variable("GIT_TRACE_PACK_ACCESS"));
}

TEST_CASE("a ref named like the first 39 digits of an old blob id does not change the old text") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(run_git(repo.path(), {"tag", "2904bf0e4a219074e23f5bc8d9bcadb06b21363",
                              "4a6fda792ebfe253b37b208e110b79ab78c5bc49"})
            .status == 0);
  std::vector<std::string> want{};
  for (const std::string path : {".github/workflows/test.yml", ".golangci.yml", "command_test.go",
                                 "completions.go", "completions_test.go", "doc/man_docs.go",
                                 "doc/md_docs.go", "doc/rest_docs.go", "doc/yaml_docs.go"}) {
    want.push_back(path + "|" + path + "|" + run_git(repo.path(), {"show", "HEAD:" + path}).out +
                   "|" + file_text(repo.path() + "/" + path));
  }
  CHECK(files_in(repo) == want);
}
}
