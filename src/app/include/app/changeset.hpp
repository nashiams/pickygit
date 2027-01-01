#pragma once
#include <optional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "core/names/names.hpp"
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
struct Reading {
  Changeset changes{};
  std::vector<Texts> texts{};
  Sample sample{};
};
ChangedFile describe(FileDiff diff, const FileText& text);
Result<Reading> changes_in(const Repo& repo, const Uncommitted& change, Sample sample);
Result<Reading> read_changeset(const Repo& repo);
Result<std::string> file_text(const Repo& repo, const FileDiff& file);
Result<std::string> recent_log(const Repo& repo);
}
