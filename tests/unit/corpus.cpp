#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "corpus.hpp"
#include "fixture.hpp"

namespace pickygit {
namespace {
std::vector<std::string> change_row(std::string_view repo, std::size_t number) {
  const std::string rows = file_text("tests/corpus/changes.tsv");
  std::vector<std::string> row;
  std::size_t seen = 0;
  for (const auto line : std::views::split(rows, '\n')) {
    std::vector<std::string> fields;
    for (const auto field : std::views::split(line, '\t')) {
      fields.emplace_back(field.begin(), field.end());
    }
    if (fields.size() == 5 && fields[0] == repo && ++seen == number) {
      row = fields;
    }
  }
  REQUIRE(row.size() == 5);
  return row;
}
}

const std::string& corpus_folder(const std::vector<std::string>& given) {
  static const std::string saved = [&given] {
    const auto rest = given | std::views::drop(1);
    const auto found =
        std::ranges::find_if(rest, [](const std::string& arg) { return !arg.starts_with('-'); });
    return found == rest.end() ? std::string{} : *found;
  }();
  return saved;
}

Folder real_repo(std::string_view repo, const std::string& revision, std::string_view autocrlf) {
  Folder folder = temp_folder();
  CHECK(run_git(folder.path(),
                {"clone", "-q", "--shared", "--no-checkout", "-c",
                 "core.autocrlf=" + std::string(autocrlf), "-c", "filter.lfs.process=", "-c",
                 "filter.lfs.clean=", "-c", "filter.lfs.smudge=", "-c", "filter.lfs.required=false",
                 corpus_folder() + "/" + std::string(repo) + ".git", "."})
            .status == 0);
  CHECK(run_git(folder.path(), {"checkout", "-q", "--detach", revision}).status == 0);
  return folder;
}

Folder real_change(std::string_view repo, std::size_t number, std::string_view autocrlf) {
  const std::vector<std::string> row = change_row(repo, number);
  Folder folder = real_repo(repo, row[2], autocrlf);
  CHECK(run_git(folder.path(), {"reset", "-q", row[1]}).status == 0);
  return folder;
}

Folder real_tip(std::string_view repo, std::size_t number) {
  return real_repo(repo, change_row(repo, number)[2]);
}

Folder real_conflict() {
  Folder repo = real_repo("hono", "25c236d249e09b2fe3475108370a0fb52a6b531f");
  CHECK(run_git(repo.path(), {"checkout", "-q", "-B", "main"}).status == 0);
  CHECK(run_git(repo.path(), {"branch", "other", "7cc5295ca0afdbd0beaf58dec7856a980732019c"})
            .status == 0);
  return repo;
}
}
