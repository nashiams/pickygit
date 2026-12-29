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
#include "core/imports/imports.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
#include "lang/lang.hpp"
namespace pickygit {
namespace {
constexpr std::string_view lfs_pointer = "version https://git-lfs.github.com/spec/v1\n";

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

ChangedFile changed(FileDiff diff, const FileText& text) {
  const std::string_view shown = plan_detail::deleted(diff) ? text.old_text : text.new_text;
  const bool binary = text.binary || text.filter == "lfs" || shown.starts_with(lfs_pointer);
  ChangedFile file{.diff = std::move(diff),
                   .code = false,
                   .binary = binary,
                   .link = text.link,
                   .whole = text.old_text.starts_with(lfs_pointer),
                   .imports = {},
                   .old_imports = {},
                   .new_bytes = text.new_bytes};
  file.language = languages().language_of(file.diff.new_path);
  file.old_language = languages().language_of(file.diff.old_path);
  if (!file.binary) {
    std::optional<std::vector<Import>> imports =
        languages().imports_of(file.diff.new_path, text.new_text);
    file.code = imports.has_value();
    file.imports = std::move(imports).value_or(std::vector<Import>{});
    file.old_imports =
        languages().imports_of(file.diff.old_path, text.old_text).value_or(std::vector<Import>{});
  }
  return file;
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
    files.push_back(changed(std::move((*diffs)[at]), (*texts)[at]));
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
                   .tree = session.history.now.tree,
                   .branch = std::move(session.branch),
                   .files = std::move(session.files),
                   .plan = std::move(session.history.now.plan),
                   .style = std::move(session.style),
                   .version = session.history.now.version};
  });
}
}
