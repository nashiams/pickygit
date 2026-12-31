#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/diff/utf8.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
std::unexpected<Error> refuse(std::string message) {
  return std::unexpected(Error{Exit::usage, std::move(message)});
}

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

Result<std::string> file_text(const Repo& repo, const FileDiff& file) {
  return repo.git.run({"cat-file", "blob", file.new_mode.empty() ? file.old_id : file.new_id});
}

Result<std::string> recent_log(const Repo& repo) {
  return repo.git.run({"log", "-n", "300", "--ignore-missing", "--abbrev=8", "--no-show-signature",
                       "--encoding=UTF-8", "--format=%h %s", "HEAD"});
}

Result<Planned> plan_uncommitted(const std::string& folder) {
  return open_session(folder).transform([](Session session) {
    return Planned{.base = session.history.now.base,
                   .branch = std::move(session.branch),
                   .files = std::move(session.files),
                   .plan = std::move(session.history.now.plan),
                   .style = std::move(session.style),
                   .version = session.history.now.version};
  });
}
}
