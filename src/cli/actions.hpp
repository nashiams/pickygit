#pragma once
#include "app/session.hpp"
#include "core/base.hpp"
#include "tui/tui.hpp"
namespace pickygit {
Result<void> show_repo(const Session& session, State& state);
State carry_out(Session& session, State state, const Action& action);
}
