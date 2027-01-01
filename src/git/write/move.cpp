#include <cstdint>
#include <expected>
#include <regex>

#include "git/write/move.hpp"
namespace pickygit {
namespace {
Result<std::string> moved_once(const Repo& repo, const BranchMove& move, const std::string& kept) {
  const Error changed{Exit::repo_changed, "the repo changed since the plan; run pickygit again"};
  const std::string ref = move.branch ? "refs/heads/" + *move.branch : "HEAD";
  const std::string from = move.from.value_or("");
  if (repo.git.run({"symbolic-ref", "HEAD"}).transform(one_line).value_or("HEAD") != ref) {
    return std::unexpected(changed);
  }
  const std::string orders = "start\n" + (move.from ? "create " + kept + " " + from + "\n" : "") +
                             (move.branch ? "" : "option no-deref\n") + "update " + ref + " " +
                             move.to + " " + from + "\ncommit\n";
  const Result<std::string> moved =
      repo.git.run({"update-ref", "-m", "pickygit apply", "--stdin"}, orders, logged(repo));
  const Result<std::string> tip = repo.git.run({"rev-parse", "--verify", ref}).transform(one_line);
  if (moved || tip == move.to) {
    return move.from ? kept : "";
  }
  return std::unexpected(tip.value_or("") == from ? moved.error() : changed);
}
}

Result<std::string> move_branch(const Repo& repo, const BranchMove& move) {
  constexpr std::uint32_t tries = 10;
  return repo.git
      .run({"for-each-ref", "--count=1", "--sort=-version:refname", "--format=%(refname:strip=3)",
            "refs/pickygit/backup/[0-9]*"})
      .and_then([&](const std::string& highest) {
        const std::uint32_t last = to_number(one_line(highest)).value_or(0);
        Result<std::string> moved{};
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
  return repo.git.run({"write-tree"}, {}, logged(repo)).transform(one_line);
}

Result<void> sync_index(const Repo& repo, const std::string& base, const std::string& tip) {
  return repo.git.run({"diff-tree", "-r", "--no-renames", "--ignore-submodules=none", base, tip})
      .and_then([&repo](const std::string& changed) {
        const std::regex entry(":[0-7]+ ([0-7]+) [0-9a-f]+ ([0-9a-f]+) [A-Z]\t");
        return repo.git.run({"update-index", "--index-info"},
                            std::regex_replace(changed, entry, "$1 $2\t"), logged(repo));
      })
      .transform([](const std::string&) {});
}
}
