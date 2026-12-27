#pragma once
#include <doctest/doctest.h>

#include <string>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"

namespace pickygit {
inline Uncommitted change_in(const std::string& folder) {
  const Result<Repo> repo = find_repo(git_in(folder));
  CHECK(repo);
  const Result<Uncommitted> change = read_change(repo.value_or(Repo{}));
  CHECK(change);
  return change.value_or(Uncommitted{});
}
}
