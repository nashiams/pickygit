#include <functional>
#include <optional>

#include "app/changeset.hpp"
#include "app/folder.hpp"
#include "app/patiently.hpp"
#include "app/session.hpp"
#include "commits.hpp"
#include "core/apply/record.hpp"
#include "git/env.hpp"
#include "git/repo.hpp"
#include "git/write/commits.hpp"
#include "git/write/move.hpp"
#include "planned.hpp"
namespace pickygit {
namespace {
Result<std::string> written(const Session& planned, const SavedFolder& folder,
                            const std::vector<ReadyCommit>& commits, bool sign) {
  const Changeset& changes = planned.changes();
  const std::function<void()> give_back = sign ? lend_terminal() : [] {};
  Result<std::string> tip = changes.unborn ? "" : changes.base;
  for (const ReadyCommit& commit : commits) {
    tip = tip.and_then([&](const std::string& parent) {
      return folder.replace(message_file, commit.message).and_then([&] {
        return write_commit(planned.repo(),
                            {.parent = parent.empty() ? std::nullopt : std::optional(parent),
                             .tree = commit.tree,
                             .message_file = folder.file(message_file)},
                            sign);
      });
    });
  }
  give_back();
  return tip;
}
}

Result<std::string> write_commits(const Session& planned, const std::vector<ReadyCommit>& commits,
                                  bool sign) {
  const Changeset& changes = planned.changes();
  const SavedFolder saved = saved_folder(planned.repo());
  Result<std::string> backup{};
  const Result<void> applied = saved.locked([&] {
    return still_planned(planned)
        .and_then([&] { return written(planned, saved.inside("apply"), commits, sign); })
        .and_then([&](const std::string& tip) {
          return patiently([&] { return index_tree(planned.repo()); })
              .and_then([&](const std::string& index) {
                return saved.append("ops.jsonl", applied_line({.tip = tip, .index = index}));
              })
              .and_then([&] {
                backup = move_branch(
                    planned.repo(),
                    {.branch = changes.branch,
                     .from = changes.unborn ? std::nullopt : std::optional(changes.base),
                     .to = tip});
                return backup.transform([](const std::string&) {});
              });
        });
  });
  return applied.and_then([&backup] { return backup; });
}
}
