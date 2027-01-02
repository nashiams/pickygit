#pragma once
#include <memory>
#include <string>

#include "app/changeset.hpp"
#include "app/folder.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
namespace pickygit {
struct Repo;
class Session {
 public:
  static Result<Session> open(const std::string& path);
  Result<void> take(const Step& step, bool agent = false, bool renumbers = false);
  Result<void> read_again();
  const std::string& folder() const;
  const std::string& notice() const { return notice_; }
  const std::string& log() const { return log_; }
  const Repo& repo() const { return *repo_; }
  const Changeset& changes() const { return changes_; }
  const SavedPlan& saved() const { return history_.now; }

 private:
  explicit Session(const Repo& found);
  Result<void> load();
  Result<void> resume(Log log, const std::string& text);

  std::shared_ptr<const Repo> repo_;
  SavedFolder folder_;
  Changeset changes_{};
  EditHistory history_{};
  std::string log_{};
  std::string notice_{};
};
std::string snapshot(const Changeset& changes, const SavedPlan& now);
}
