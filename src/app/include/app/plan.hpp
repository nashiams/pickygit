#pragma once
#include <optional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct Repo;
struct Uncommitted;
struct Planned {
  std::string base;
  std::string tree;
  std::optional<std::string> branch;
  std::vector<ChangedFile> files;
  Plan plan;
};
Result<Planned> plan_uncommitted(const std::string& folder);
Result<std::vector<ChangedFile>> files_of(const Repo& repo, const Uncommitted& change);
}
