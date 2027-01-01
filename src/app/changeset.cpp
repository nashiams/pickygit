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
#include "core/group/group.hpp"
#include "core/names/names.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/test_files.hpp"
#include "core/title/opening.hpp"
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

Result<Reading> changes_in(const Repo& repo, const Uncommitted& change, Sample sample) {
  Result<std::vector<FileDiff>> diffs = parsed(change.diff);
  if (!diffs) {
    return std::unexpected(diffs.error());
  }
  Result<std::vector<FileText>> read = read_files(repo, change, *diffs);
  if (!read) {
    return std::unexpected(read.error());
  }
  Changeset changes{
      .base = change.base, .tree = change.tree, .branch = change.branch, .unborn = change.unborn};
  std::vector<Texts> texts;
  for (std::size_t at = 0; at < diffs->size(); ++at) {
    FileText& text = (*read)[at];
    changes.files.push_back(describe(std::move((*diffs)[at]), text));
    texts.push_back({.before = std::move(text.old_text), .after = std::move(text.new_text)});
  }
  changes.files = with_names(with_tests(std::move(changes.files), sample.paths), texts, sample);
  changes.links = name_links(changes.files, texts, sample);
  return Reading{std::move(changes), std::move(texts), std::move(sample)};
}

Result<Reading> read_changeset(const Repo& repo) {
  return read_change(repo).and_then([&](const Uncommitted& change) {
    Result<Sample> read = change.diff.empty() ? Result<Sample>{} : read_sample(repo, change);
    return read.and_then([&](Sample& sample) {
      return changes_in(repo, change, std::move(sample)).and_then([&](Reading reading) {
        return read_history(repo, change).transform([&](const History& commits) {
          reading.changes.style = style_of(commits);
          return std::move(reading);
        });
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
