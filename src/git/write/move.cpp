#include <cstdint>
#include <expected>

#include "git/write/move.hpp"
namespace pickygit {
namespace {
Result<void> moved_once(const Repo& repo, const BranchMove& move, const std::string& backup) {
  const Error changed{Exit::repo_changed, "the repo changed since the plan; run pickygit again"};
  const std::string ref = move.branch ? "refs/heads/" + *move.branch : "HEAD";
  const std::string from = move.from.value_or("");
  if (repo.git.run({"symbolic-ref", "HEAD"}).transform(one_line).value_or("HEAD") != ref) {
    return std::unexpected(changed);
  }
  const Result<std::string> moved =
      repo.git.run({"update-ref", "-m", "pickygit apply", "--stdin"},
                   "start\n" + (move.from ? "create " + backup + " " + from + "\n" : "") +
                       (move.branch ? "" : "option no-deref\n") + "update " + ref + " " + move.to +
                       " " + from + "\ncommit\n");
  if (moved) {
    return {};
  }
  const Result<std::string> tip = repo.git.run({"rev-parse", "--verify", ref});
  return std::unexpected(tip.transform(one_line).value_or("") == from ? moved.error() : changed);
}
}

Result<void> move_branch(const Repo& repo, const BranchMove& move) {
  constexpr std::uint32_t tries = 10;
  return repo.git
      .run({"for-each-ref", "--count=1", "--sort=-version:refname", "--format=%(refname:strip=3)",
            "refs/pickygit/backup/[0-9]*"})
      .and_then([&](const std::string& highest) {
        const std::uint32_t last = to_number(one_line(highest)).value_or(0);
        Result<void> moved{};
        for (std::uint32_t turn = 1; turn <= tries; ++turn) {
          const std::string backup = "refs/pickygit/backup/" + std::to_string(last + turn);
          moved = moved_once(repo, move, backup);
          if (!moved.error_or(Error{}).message.contains(backup)) {
            return moved;
          }
        }
        return moved;
      });
}

Result<std::string> index_tree(const Repo& repo) {
  return repo.git.run({"write-tree"}).transform(one_line);
}

Result<void> sync_index(const Repo& repo) {
  return repo.git.run({"reset", "-q"}).transform([](const std::string&) {});
}
}
