#pragma once
#include <optional>
#include <string>

#include "core/base.hpp"
#include "git/repo.hpp"
namespace pickygit {
struct BranchMove {
  std::optional<std::string> branch{};
  std::optional<std::string> from{};
  std::string to{};
};
Result<std::string> move_branch(const Repo& repo, const BranchMove& move);
Result<std::string> index_tree(const Repo& repo);
Result<void> sync_index(const Repo& repo, const std::string& base, const std::string& tip);
}
