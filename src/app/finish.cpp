#include <expected>
#include <optional>
#include <string>

#include "app/finish.hpp"
#include "core/apply/record.hpp"
#include "core/edit/edit.hpp"
#include "git/repo.hpp"
#include "git/write/move.hpp"
namespace pickygit {
namespace {
Result<bool> behind(const Repo& repo, const Applied& applied) {
  return repo.git.run({"cat-file", "--batch-check=%(objectname)"}, "HEAD\nHEAD^{tree}")
      .and_then([&](const std::string& head) -> Result<bool> {
        const std::string tip = applied.tip + "\n";
        if (!head.starts_with(tip) || head == tip + applied.index + "\n") {
          return false;
        }
        return index_tree(repo).transform(
            [&applied](const std::string& index) { return index == applied.index; });
      });
}
}

Result<bool> finish_apply(const Repo& repo, const SavedFolder& saved) {
  const Result<std::string> log = saved.read_or_empty("ops.jsonl");
  if (!log) {
    return std::unexpected(log.error());
  }
  const std::optional<Applied> applied = last_applied(*log);
  const auto start = log_start(*log);
  if (!applied || !start) {
    return false;
  }
  return behind(repo, *applied).and_then([&](bool old) {
    return (old ? sync_index(repo, start->front(), applied->tip) : Result<void>())
        .and_then([&] { return saved.cut("ops.jsonl", log->rfind("\n{") + 1); })
        .transform([old] { return old; });
  });
}
}
