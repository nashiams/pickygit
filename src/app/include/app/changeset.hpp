#pragma once
#include <optional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
namespace pickygit {
struct FileText;
struct Repo;
struct Uncommitted;
struct Changeset {
  std::string base{};
  std::string tree{};
  std::optional<std::string> branch{};
  bool unborn{};
  std::vector<ChangedFile> files{};
  Links links{};
  Style style{};
};
ChangedFile describe(FileDiff diff, const FileText& text);
Result<std::vector<ChangedFile>> files_of(const Repo& repo, const Uncommitted& change);
Result<Changeset> read_changeset(const Repo& repo);
Result<std::string> file_text(const Repo& repo, const FileDiff& file);
Result<std::string> recent_log(const Repo& repo);
}
