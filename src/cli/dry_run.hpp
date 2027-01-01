#pragma once
#include "apply/preparation.hpp"
#include "core/base.hpp"
namespace pickygit {
Result<Progress> dry_run(const Session& session, bool sound);
}
