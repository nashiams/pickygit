#pragma once
#include <vector>

#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
#include "tui/tui.hpp"

namespace pickygit {
struct Hono {
  std::vector<ChangedFile> files{};
  Links links{};
  Plan plan{};
  std::vector<Facts> facts{};
  std::vector<LogRow> log{};
};
const Hono& hono();
State as_drafts(State state);
State screen_of(const Plan& planned, View view);
State saved_screen(View view);
}
