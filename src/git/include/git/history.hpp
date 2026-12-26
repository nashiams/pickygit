#pragma once
#include <string_view>

#include "core/base.hpp"
#include "core/title/history.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
namespace pickygit {
Result<History> read_history(const Repo& repo, const Uncommitted& change);
namespace history_detail {
bool names_commitlint(std::string_view names);
}
}
