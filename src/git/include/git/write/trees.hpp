#pragma once
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/plan/trees.hpp"
#include "git/repo.hpp"
namespace pickygit {
struct Draft {
  std::string commit{};
  std::string tree{};
};
Result<std::vector<Draft>> write_trees(const Repo& repo, const std::optional<std::string>& base,
                                       std::span<const TreeStep> steps);
}
