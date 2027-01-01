#include <filesystem>
#include <system_error>
#include <vector>

#include "git/write/commits.hpp"
namespace pickygit {
Result<GitCommand> message_hook(const Repo& repo, const std::string& tree,
                                const std::string& message_file) {
  const std::string index = utf8_text(git_path(repo, "pickygit/hook.index"));
  std::error_code unborn{};
  std::filesystem::remove(native(index + ".lock"), unborn);
  std::filesystem::copy_file(git_path(repo, "index"), native(index),
                             std::filesystem::copy_options::overwrite_existing, unborn);
  return repo.git.run({"read-tree", "-i", "-m", tree}, {}, {.file = index, .log = {}})
      .transform([&](const std::string&) {
        return GitCommand{.args = {repo.git.program, "hook", "run", "--ignore-missing",
                                   "commit-msg", "--", message_file},
                          .env = {"GIT_INDEX_FILE=" + index, "GIT_EDITOR=:"}};
      });
}

Result<bool> signs_commits(const Repo& repo) {
  return repo.git.run({"config", "--type=bool", "--default=false", "--get", "commit.gpgSign"})
      .transform([](const std::string& out) { return out == "true\n"; });
}

Result<std::string> write_commit(const Repo& repo, const NewCommit& commit, bool sign) {
  std::vector<std::string> args{"-c", "i18n.commitEncoding=utf8", "commit-tree", commit.tree,
                                "-F", commit.message_file};
  if (commit.parent) {
    args.insert(args.end(), {"-p", *commit.parent});
  }
  if (sign) {
    args.emplace_back("-S");
  }
  return (sign ? repo.git.run_lent(args) : repo.git.run(args)).transform(one_line);
}
}
