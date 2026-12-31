#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/folder.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
namespace pickygit {
struct Repo;
struct Session {
  std::shared_ptr<const Repo> repo{};
  std::string folder{};
  SavedFolder saved{};
  std::optional<std::string> branch{};
  std::vector<ChangedFile> files{};
  std::vector<Slot> slots{};
  Style style{};
  EditHistory history{};
  std::string log{};
};
Result<Session> open_session(const std::string& folder);
Result<void> take(Session& session, const Step& step);
}
