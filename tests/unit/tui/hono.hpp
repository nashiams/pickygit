#pragma once
#include <vector>

#include "app/session.hpp"
#include "core/plan/plan.hpp"
#include "tui/tui.hpp"

namespace pickygit {
struct Hono {
  Session session;
  std::vector<LogRow> log{};
};
const Hono& hono();
State screen_of(const Plan& planned, View view);
}
