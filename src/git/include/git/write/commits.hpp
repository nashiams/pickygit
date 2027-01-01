#pragma once
#include <optional>
#include <string>

#include "core/base.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
struct NewCommit {
  std::optional<std::string> parent{};
  std::string tree{};
  std::string message_file{};
};
Result<GitCommand> message_hook(const Repo& repo, const std::string& tree,
                                const std::string& message_file);
Result<bool> signs_commits(const Repo& repo);
Result<std::string> write_commit(const Repo& repo, const NewCommit& commit, bool sign);
}
