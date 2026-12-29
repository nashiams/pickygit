#pragma once
#include <doctest/doctest.h>

#include <string>
#include <system_error>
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

inline std::string system_reason(std::errc posix_code, int windows_code) {
  return std::error_code(posix() ? static_cast<int>(posix_code) : windows_code,
                         std::system_category())
      .message();
}

inline const std::string not_empty = system_reason(std::errc::directory_not_empty, 145);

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
