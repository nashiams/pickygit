#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct Session {
  std::string folder{};
  std::filesystem::path place{};
  std::string shown{};
  std::optional<std::string> branch{};
  std::vector<ChangedFile> files{};
  History history{};
  std::string log{};
};
Result<Session> open_session(const std::string& folder);
Result<void> take(Session& session, const Step& step);
}
