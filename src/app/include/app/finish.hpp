#pragma once
#include "app/folder.hpp"
#include "core/base.hpp"
namespace pickygit {
Result<bool> finish_apply(const Repo& repo, const SavedFolder& saved);
}
