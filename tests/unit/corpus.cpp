#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/diff/diff.hpp"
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

std::vector<FileDiff> real_diff(std::string_view repo, std::size_t number,
                                const std::vector<std::string>& paths) {
  const std::vector<std::string> row = change_row(repo, number);
  std::vector<std::string> args{"-c",
                                "core.quotePath=false",
                                "-c",
                                "diff.suppressBlankEmpty=false",
                                "diff",
                                "--no-color",
                                "--no-ext-diff",
                                "--no-textconv",
                                "--binary",
                                "--full-index",
                                "--src-prefix=a/",
                                "--dst-prefix=b/",
                                "--histogram",
                                "--indent-heuristic",
                                "-U3",
                                "--inter-hunk-context=0",
                                "-M",
                                "-l1000",
                                row[1],
                                row[2],
                                "--"};
  args.insert(args.end(), paths.begin(), paths.end());
  const Ran ran = run_git(corpus_folder() + "/" + std::string(repo) + ".git", args);
  CHECK(ran.status == 0);
  std::optional<std::vector<FileDiff>> files = parse_diff(ran.out);
  REQUIRE(files.has_value());
  return std::move(*files);
}
}
