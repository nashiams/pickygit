#pragma once
#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "fixture.hpp"

namespace pickygit {
inline Session opened(const std::string& folder) {
  CHECK(set_environment("GIT_TEST_DISALLOW_ABBREVIATED_OPTIONS", "1"));
  Result<Session> session = Session::open(folder);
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
  const Result<void> taken = session.take(step);
  REQUIRE(taken);
}

inline std::string plan_line(const Session& session, const SavedPlan& saved) {
  const std::vector<ChangedFile>& files = session.changes().files;
  return write_plan_json(files, slots_of(files), saved);
}

inline std::string step_line(const Session& session, std::uint64_t version, const Step& step) {
  const std::vector<ChangedFile>& files = session.changes().files;
  return log_line(files, slots_of(files), version, step);
}

inline std::vector<bool> marks_of(const Session& session) {
  std::vector<bool> marks;
  for (const Commit& commit : session.saved().plan.commits) {
    marks.push_back(commit.reviewed);
  }
  return marks;
}
}
