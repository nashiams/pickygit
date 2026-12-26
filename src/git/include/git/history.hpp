#pragma once
#include "core/base.hpp"
#include "core/title/title.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
namespace pickygit {
Result<History> read_history(const Repo& repo, const Uncommitted& change);
}
