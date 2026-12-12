#pragma once
#include <optional>
#include <string>

#include "core/base.hpp"
#include "git/repo.hpp"
namespace pickygit {
struct Uncommitted {
  std::string base{};
  std::string tree{};
  std::string diff{};
  std::optional<std::string> branch{};
};
Result<Uncommitted> read_change(const Repo& repo);
}
