#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "corpus.hpp"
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

std::string data(const std::string& text) {
  return "data " + std::to_string(text.size()) + "\n" + text + "\n";
}

Folder moved_files(int count) {
  Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  std::string blobs{};
  std::string commit = "commit refs/heads/many\ncommitter many <many@example.com> 0 +0000\n" +
                       data("many") + "from HEAD^0\n";
  for (int at = 0; at < count; ++at) {
    blobs += "blob\n" + data(text(at, "END\n"));
    commit += "M 100644 inline " + name("many/a", at) + "\n" + data(text(at, "end\n"));
  }
  CHECK(run_git(repo.path(), {"fast-import", "--quiet"}, blobs + commit).status == 0);
  CHECK(run_git(repo.path(), {"reset", "-q", "refs/heads/many"}).status == 0);
  for (int at = 0; at < count; ++at) {
    write_file(repo.path() + "/" + name("moved/b", at), text(at, "END\n"));
  }
  return repo;
}

std::vector<std::string> files_in(const Folder& folder) {
  const Result<Repo> repo = find_repo(git_in(folder.path()));
  REQUIRE(repo);
  const Result<Uncommitted> change = read_change(*repo);
  REQUIRE(change);
  const std::optional<std::vector<FileDiff>> files = parse_diff(change->diff);
  REQUIRE(files.has_value());
  const Result<std::vector<FileText>> texts = read_files(*repo, *change, *files);
  REQUIRE(texts);
  REQUIRE(texts->size() == files->size());
  std::vector<std::string> found{};
  for (std::size_t at = 0; at < files->size(); ++at) {
    const FileDiff& file = (*files)[at];
    const FileText& sides = (*texts)[at];
    found.push_back(file.old_path + "|" + file.new_path + "|" + sides.old_text + "|" +
                    sides.new_text);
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
  CHECK(set_environment("GIT_TRACE_PACK_ACCESS", "1"));
  std::vector<std::string> want{};
  for (int at = 0; at < 1001; ++at) {
    want.push_back(name("many/a", at) + "|" + name("many/a", at) + "|" + text(at, "end\n") + "|");
    want.push_back(name("moved/b", at) + "|" + name("moved/b", at) + "||" + text(at, "END\n"));
  }
  std::ranges::sort(want);
  CHECK(files_in(repo) == want);
  CHECK(remove_environment("GIT_TRACE_PACK_ACCESS"));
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
