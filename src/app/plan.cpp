#include <cstddef>
#include <expected>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/diff/utf8.hpp"
#include "core/imports/imports.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "core/title/style.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"
#include "lang/lang.hpp"
#include "plan_file.hpp"
namespace pickygit {
namespace {
constexpr std::string_view lfs_pointer = "version https://git-lfs.github.com/spec/v1\n";

struct Kind {
  bool binary{};
  bool link{};
};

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

void record(std::map<std::string, Kind>& kinds, std::string_view header, std::string_view path) {
  Kind& kind = kinds[std::string(path)];
  if (header.starts_with(':')) {
    const std::string_view new_mode = header.substr(8, 6);
    const std::string_view mode = new_mode == "000000" ? header.substr(1, 6) : new_mode;
    kind.link = plan_detail::is_link(mode);
  } else {
    kind.binary = header.starts_with('-');
  }
}

std::map<std::string, Kind> kinds_of(std::string_view listed) {
  std::map<std::string, Kind> kinds;
  std::string_view header;
  std::size_t paths = 0;
  for (const auto part : std::views::split(listed, '\0')) {
    const std::string_view field(part.begin(), part.end());
    if (paths > 0) {
      paths -= 1;
      if (paths == 0) {
        record(kinds, header, field);
      }
    } else if (field.starts_with(':')) {
      header = field;
      paths = field.substr(field.rfind(' ') + 1).starts_with('R') ? 2 : 1;
    } else if (!field.empty()) {
      header = field;
      const std::string_view path = field.substr(field.find('\t', field.find('\t') + 1) + 1);
      if (path.empty()) {
        paths = 2;
      } else {
        record(kinds, header, path);
      }
    }
  }
  return kinds;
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

ChangedFile changed(FileDiff diff, const FileText& text, const Kind& kind) {
  const std::string_view shown = plan_detail::deleted(diff) ? text.old_text : text.new_text;
  const bool binary = kind.binary || text.filter == "lfs" || shown.starts_with(lfs_pointer);
  ChangedFile file{.diff = std::move(diff),
                   .code = false,
                   .binary = binary,
                   .link = kind.link,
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
  const Result<std::string> listed =
      repo.git.run({"diff", "--raw", "--numstat", "-z", "--no-textconv", "--ignore-submodules=none",
                    "-M", "-l1000", change.base, change.tree});
  if (!listed) {
    return std::unexpected(listed.error());
  }
  const Result<History> history = read_history(repo, change);
  if (!history) {
    return std::unexpected(history.error());
  }
  std::map<std::string, Kind> kinds = kinds_of(*listed);
  Planned planned{.base = change.base,
                  .tree = change.tree,
                  .branch = change.branch,
                  .files = {},
                  .plan = {},
                  .style = style_of(*history)};
  for (std::size_t at = 0; at < diffs->size(); ++at) {
    const Kind kind = kinds[(*diffs)[at].new_path];
    planned.files.push_back(changed(std::move((*diffs)[at]), (*texts)[at], kind));
  }
  std::optional<SavedPlan> saved = app_detail::saved_plan(repo, planned);
  if (saved) {
    planned.version = saved->version;
    planned.plan = std::move(saved->plan);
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
