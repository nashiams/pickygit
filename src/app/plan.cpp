#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/diff/utf8.hpp"
#include "core/imports/imports.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
#include "lang/lang.hpp"
#include "plan_file.hpp"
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

std::optional<std::vector<Import>> imports_of(const std::string& path, std::string_view text) {
  return code_of(path, text).transform([&path](const Code& code) {
    std::vector<Import> imports;
    for (const std::string& import : code.imports) {
      for (Import& candidate : candidates(code.language, path, import)) {
        imports.push_back(std::move(candidate));
      }
    }
    return imports;
  });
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
  if (!file.binary) {
    std::optional<std::vector<Import>> imports = imports_of(file.diff.new_path, text.new_text);
    file.code = imports.has_value();
    file.imports = std::move(imports).value_or(std::vector<Import>{});
    file.old_imports =
        imports_of(file.diff.old_path, text.old_text).value_or(std::vector<Import>{});
  }
  return file;
}
}

Result<Planned> plan_diff(const Repo& repo, const Uncommitted& change) {
  Result<std::vector<FileDiff>> diffs = parsed(change.diff);
  if (!diffs) {
    return std::unexpected(diffs.error());
  }
  const Result<std::vector<FileText>> texts = read_files(repo, change, *diffs);
  if (!texts) {
    return std::unexpected(texts.error());
  }
  Planned planned{
      .base = change.base, .tree = change.tree, .branch = change.branch, .files = {}, .plan = {}};
  for (std::size_t at = 0; at < diffs->size(); ++at) {
    planned.files.push_back(changed(std::move((*diffs)[at]), (*texts)[at]));
  }
  std::optional<Plan> saved = app_detail::saved_plan(repo, planned);
  if (saved) {
    planned.plan = *std::move(saved);
    return planned;
  }
  planned.plan = plan(planned.files);
  return app_detail::save_plan(repo, planned).transform([&planned] { return std::move(planned); });
}

Result<Planned> plan_uncommitted(const std::string& folder) {
  const Result<Repo> repo =
      find_git(folder).and_then([](const Git& git) { return find_repo(git); });
  if (!repo) {
    return std::unexpected(repo.error());
  }
  return read_change(*repo).and_then(
      [&repo](const Uncommitted& change) { return plan_diff(*repo, change); });
}
}
