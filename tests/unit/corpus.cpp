#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "core/title/history.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"

namespace pickygit {
const std::string& corpus_folder(const std::vector<std::string>& given) {
  static const std::string saved = [&given] {
    const auto rest = given | std::views::drop(1);
    const auto found =
        std::ranges::find_if(rest, [](const std::string& arg) { return !arg.starts_with('-'); });
    return found == rest.end() ? std::string{} : *found;
  }();
  return saved;
}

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

Folder real_change(std::string_view repo, std::size_t number) {
  const std::vector<std::string> row = change_row(repo, number);
  Folder folder = temp_folder();
  CHECK(run_git(folder.path(),
                {"clone", "-q", "--shared", "--no-checkout", "-c", "core.autocrlf=false",
                 corpus_folder() + "/" + std::string(repo) + ".git", "."})
            .status == 0);
  CHECK(run_git(folder.path(), {"checkout", "-q", "--detach", row[2]}).status == 0);
  CHECK(run_git(folder.path(), {"reset", "-q", row[1]}).status == 0);
  return folder;
}

History real_history(std::string_view repo, const std::string& folder) {
  const std::vector<std::string> row = change_row(repo, 1);
  const Result<History> history =
      read_history(Repo{.git = git_in(folder), .git_dir = {}},
                   Uncommitted{.base = row[1], .tree = row[2], .diff = {}, .branch = {}});
  CHECK(history);
  return history.value_or(History{});
}
}
