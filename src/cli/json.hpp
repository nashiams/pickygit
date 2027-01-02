#pragma once
#include <string>

#include "apply/preparation.hpp"
#include "core/plan/problems.hpp"
namespace pickygit {
class Session;
std::string plan_json(const Session& session, const Problems& found);
std::string dry_run_json(const Problems& found, const Progress& run);
}
