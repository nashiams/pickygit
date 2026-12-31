#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
namespace pickygit {
struct FileText;
struct Repo;
struct Uncommitted;
struct Planned {
  std::string base;
  std::optional<std::string> branch;
  std::vector<ChangedFile> files;
  Plan plan;
  Style style;
  std::uint64_t version{};
};
Result<Planned> plan_uncommitted(const std::string& folder);
ChangedFile describe(FileDiff diff, const FileText& text);
Result<std::vector<ChangedFile>> files_of(const Repo& repo, const Uncommitted& change);
Result<std::string> file_text(const Repo& repo, const FileDiff& file);
Result<std::string> recent_log(const Repo& repo);
}
