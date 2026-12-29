#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/title/title.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
std::vector<std::string> change_row(std::string_view repo, std::string_view range) {
  constexpr std::string_view dots = "..";
  const std::size_t at = range.find(dots);
  REQUIRE(at != std::string_view::npos);
  const std::string_view base = range.substr(0, at);
  const std::string_view tip = range.substr(at + dots.size());
  const std::string rows = file_text("tests/corpus/changes.tsv");
  std::vector<std::string> row;
  for (const auto line : std::views::split(rows, '\n')) {
    std::vector<std::string> fields;
    for (const auto field : std::views::split(line, '\t')) {
      fields.emplace_back(field.begin(), field.end());
    }
    if (fields.size() == 5 && fields[0] == repo && fields[1].starts_with(base) &&
        fields[2].starts_with(tip)) {
      row = fields;
    }
  }
  REQUIRE_MESSAGE(row.size() == 5, "tests/corpus/changes.tsv has no " << repo << " row " << range);
  return row;
}

std::vector<FileDiff> diffed(std::string_view repo, const std::string& base, const std::string& tip,
                             const std::vector<std::string>& paths) {
  std::vector<std::string> args{"-c",
                                "core.quotePath=false",
                                "-c",
                                "diff.suppressBlankEmpty=false",
                                "diff",
                                "--no-color",
                                "--no-ext-diff",
                                "--no-textconv",
                                "--full-index",
                                "--src-prefix=a/",
                                "--dst-prefix=b/",
                                "--histogram",
                                "--submodule=short",
                                "--indent-heuristic",
                                "-U3",
                                "--inter-hunk-context=0",
                                "-O/dev/null",
                                "--ignore-submodules=none",
                                "-M",
                                "-l1000",
                                base,
                                tip,
                                "--"};
  args.insert(args.end(), paths.begin(), paths.end());
  const Ran ran = run_git(corpus_folder() + "/" + std::string(repo) + ".git", args);
  CHECK(ran.status == 0);
  std::optional<std::vector<FileDiff>> files = parse_diff(ran.out);
  REQUIRE(files.has_value());
  return std::move(*files);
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

Folder real_change(std::string_view repo, std::string_view range, std::string_view autocrlf) {
  const std::vector<std::string> row = change_row(repo, range);
  Folder folder = real_repo(repo, row[2], autocrlf);
  CHECK(run_git(folder.path(), {"reset", "-q", row[1]}).status == 0);
  return folder;
}

Folder real_tip(std::string_view repo, std::string_view range) {
  return real_repo(repo, change_row(repo, range)[2]);
}

Folder real_conflict() {
  Folder repo = real_repo("hono", "25c236d249e09b2fe3475108370a0fb52a6b531f");
  CHECK(run_git(repo.path(), {"checkout", "-q", "-B", "main"}).status == 0);
  CHECK(run_git(repo.path(), {"branch", "other", "7cc5295ca0afdbd0beaf58dec7856a980732019c"})
            .status == 0);
  return repo;
}

std::vector<FileDiff> real_diff(std::string_view repo, std::string_view range,
                                const std::vector<std::string>& paths) {
  const std::vector<std::string> row = change_row(repo, range);
  return diffed(repo, row[1], row[2], paths);
}

std::vector<FileDiff> real_commit(std::string_view repo, std::string_view commit,
                                  const std::vector<std::string>& paths) {
  return diffed(repo, std::string(commit) + "^", std::string(commit), paths);
}

History real_history(std::string_view repo, std::string_view range, const std::string& folder) {
  const std::vector<std::string> row = change_row(repo, range);
  const Result<History> history =
      read_history(Repo{.git = git_in(folder), .git_dir = {}},
                   Uncommitted{.base = row[1], .tree = row[2], .diff = {}, .branch = {}});
  CHECK(history);
  return history.value_or(History{});
}
}
