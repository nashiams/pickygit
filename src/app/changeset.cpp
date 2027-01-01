#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/changeset.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/diff/utf8.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
#include "git/change.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
Result<std::vector<FileDiff>> parsed(std::string_view diff) {
  std::optional<std::vector<FileDiff>> files = parse_diff(diff);
  if (!files) {
    return refuse("cannot read git's diff output");
  }
  std::vector<std::string> paths;
  for (const FileDiff& file : *files) {
    paths.push_back(file.old_path);
    paths.push_back(file.new_path);
  }
  const std::optional<std::string> bad = first_non_utf8(paths);
  if (bad) {
    return refuse("path is not UTF-8: " + *bad);
  }
  return std::move(*files);
}
}

Result<std::vector<ChangedFile>> files_of(const Repo& repo, const Uncommitted& change) {
  Result<std::vector<FileDiff>> diffs = parsed(change.diff);
  if (!diffs) {
    return std::unexpected(diffs.error());
  }
  const Result<std::vector<FileText>> texts = read_files(repo, change, *diffs);
  if (!texts) {
    return std::unexpected(texts.error());
  }
  std::vector<ChangedFile> files;
  for (std::size_t at = 0; at < diffs->size(); ++at) {
    files.push_back(describe(std::move((*diffs)[at]), (*texts)[at]));
  }
  return files;
}

Result<Changeset> read_changeset(const Repo& repo) {
  return read_change(repo).and_then([&repo](const Uncommitted& change) {
    return files_of(repo, change).and_then([&](std::vector<ChangedFile> files) {
      return read_history(repo, change).transform([&](const History& commits) {
        Links links = links_of(files);
        return Changeset{.base = change.base,
                         .tree = change.tree,
                         .branch = change.branch,
                         .unborn = change.unborn,
                         .files = std::move(files),
                         .links = std::move(links),
                         .style = style_of(commits)};
      });
    });
  });
}

Result<std::string> file_text(const Repo& repo, const FileDiff& file) {
  return repo.git.run({"cat-file", "blob", file.new_mode.empty() ? file.old_id : file.new_id});
}

Result<std::string> recent_log(const Repo& repo) {
  return repo.git.run({"log", "-n", "300", "--ignore-missing", "--abbrev=8", "--no-show-signature",
                       "--encoding=UTF-8", "--format=%h %s", "HEAD"});
}
}
