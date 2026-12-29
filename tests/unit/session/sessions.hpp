#pragma once
#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "fixture.hpp"

namespace pickygit {
inline Session opened(const std::string& folder) {
  CHECK(set_environment("GIT_TEST_DISALLOW_ABBREVIATED_OPTIONS", "1"));
  Result<Session> session = open_session(folder);
  REQUIRE(session);
  return std::move(*session);
}

inline void took(Session& session, const Step& step) {
  const Result<void> taken = take(session, step);
  REQUIRE(taken);
}

inline std::vector<bool> marks_of(const Session& session) {
  std::vector<bool> marks;
  for (const Commit& commit : session.history.now.plan.commits) {
    marks.push_back(commit.reviewed);
  }
  return marks;
}
}
