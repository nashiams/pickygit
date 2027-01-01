#pragma once
#include <string>

#include "app/changeset.hpp"
#include "apply/preparation.hpp"
#include "core/json/plan_json.hpp"
#include "core/order/order.hpp"
#include "core/plan/problems.hpp"
namespace pickygit {
std::string plan_json(const Changeset& changes, const SavedPlan& saved, const Problems& found,
                      const Links& links);
std::string dry_run_json(const Problems& found, const Progress& run);
}
