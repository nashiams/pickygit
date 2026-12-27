#pragma once
#include <doctest/doctest.h>

#include <string>

#include "app/plan.hpp"
#include "changes.hpp"
#include "core/base.hpp"
#include "fixture.hpp"

namespace pickygit {
inline Planned planned_in(const std::string& folder) {
  CHECK(set_environment("GIT_TEST_DISALLOW_ABBREVIATED_OPTIONS", "1"));
  const Result<Planned> planned = plan_uncommitted(folder);
  CHECK(planned);
  return planned.value_or(Planned{});
}

inline Shown shown_in(const std::string& folder) {
  const Planned planned = planned_in(folder);
  return shown(planned.files, planned.plan);
}
}
