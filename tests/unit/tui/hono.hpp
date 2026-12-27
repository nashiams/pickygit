#pragma once
#include <vector>

#include "app/plan.hpp"
#include "core/plan/plan.hpp"
#include "tui/tui.hpp"

namespace pickygit {
struct Hono {
  Planned planned{};
  std::vector<LogRow> log{};
};
const Hono& hono();
State screen_of(const Plan& planned, View view);
}
