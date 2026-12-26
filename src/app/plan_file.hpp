#pragma once
#include <optional>

#include "app/plan.hpp"
#include "core/base.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "git/repo.hpp"
namespace pickygit::app_detail {
std::optional<SavedPlan> saved_plan(const Repo& repo, const Planned& planned);
Result<void> save_plan(const Repo& repo, const Planned& planned);
}
