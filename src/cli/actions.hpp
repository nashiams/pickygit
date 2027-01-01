#pragma once
#include <optional>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "core/base.hpp"
#include "tui/tui.hpp"
namespace pickygit {
Result<void> show_repo(const Session& session, State& state);
using Prepared = std::optional<Preparation>;
State carry_out(Session& session, Prepared& prepared, State state, const Action& action);
}
