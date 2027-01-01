#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change/change_in.hpp"
#include "git/env.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
#include "git/write/commits.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
const std::string message_file = ".git/pickygit/COMMIT_EDITMSG";

std::string empty_tree(const std::string& folder) {
  return said(folder, {"hash-object", "-t", "tree", "-w", "--stdin"});
}

std::string written(const Repo& repo, const NewCommit& commit, bool sign) {
  const Result<std::string> id = write_commit(repo, commit, sign);
  REQUIRE(id);
  return *id;
}
}

TEST_CASE("a commit holds its parent, its tree and its message as utf-8 text") {
  const Folder folder = empty_repo();
  const Repo repo = repo_of(folder.path());
  said(folder.path(), {"config", "i18n.commitEncoding", "latin1"});
  write_file(folder.path() + "/" + message_file,
             "gr\xc3\xb6\xc3\x9f"
             "er\n\nwhy, without a last newline");
  const Variables dates(
      {{"GIT_AUTHOR_DATE", "1700000000 +0100"}, {"GIT_COMMITTER_DATE", "1700000001 +0100"}});
  const std::string tree = empty_tree(folder.path());
  const std::string first =
      written(repo, {.parent = {}, .tree = tree, .message_file = message_file}, false);
  const std::string second =
      written(repo, {.parent = first, .tree = tree, .message_file = message_file}, false);
  const std::string rest =
      "author Pickygit <pickygit@example.com> 1700000000 +0100\n"
      "committer Pickygit <pickygit@example.com> 1700000001 +0100\n\n"
      "gr\xc3\xb6\xc3\x9f"
      "er\n\nwhy, without a last newline";
  CHECK(run_git(folder.path(), {"cat-file", "-p", first}).out == "tree " + tree + "\n" + rest);
  CHECK(run_git(folder.path(), {"cat-file", "-p", second}).out ==
        "tree " + tree + "\nparent " + first + "\n" + rest);
}

TEST_CASE("a commit without a tree fails with git's line") {
  const Folder folder = empty_repo();
  write_file(folder.path() + "/" + message_file, "title\n");
  CHECK(usage_error(write_commit(
            repo_of(folder.path()),
            {.parent = {}, .tree = std::string(40, '1'), .message_file = message_file}, false)) ==
        "git commit-tree failed: fatal: " + std::string(40, '1') + " is not a valid object");
}

TEST_CASE("commits are signed with the user's ssh key while the terminal is lent once") {
  const Folder folder = empty_repo();
  const Repo repo = repo_of(folder.path());
  CHECK(signs_commits(repo) == false);
  said(folder.path(), {"config", "commit.gpgSign", "yes"});
  CHECK(signs_commits(repo) == true);
  said(folder.path(), {"-c", "alias.key=!ssh-keygen -q -t ed25519 -N '' -f .git/key", "key"});
  write_file(folder.path() + "/.git/signers",
             "pickygit@example.com " + file_text(folder.path() + "/.git/key.pub"));
  said(folder.path(), {"config", "gpg.format", "ssh"});
  said(folder.path(), {"config", "user.signingkey", ".git/key"});
  said(folder.path(), {"config", "gpg.ssh.allowedSignersFile", ".git/signers"});
  write_file(folder.path() + "/" + message_file, "title\n");
  const std::string tree = empty_tree(folder.path());
  const auto give_back = lend_terminal();
  const std::string first =
      written(repo, {.parent = {}, .tree = tree, .message_file = message_file}, true);
  const std::string second =
      written(repo, {.parent = first, .tree = tree, .message_file = message_file}, true);
  give_back();
  said(folder.path(), {"verify-commit", first, second});
  CHECK(said(folder.path(), {"log", "--format=%H %s", second}) ==
        second + " title\n" + first + " title");
}

TEST_CASE("the commit-msg hook sees an index equal to the files, and only changed files are read") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = repo_of(folder.path());
  const std::string staged = said(folder.path(), {"write-tree"});
  const std::string tree = change_in(folder.path()).tree;
  const std::string changed =
      said(folder.path(), {"diff", "--name-only", "--diff-filter=d", "HEAD", tree});
  make_script(folder.path() + "/.git/hooks/commit-msg",
              "#!/bin/sh\n"
              "git write-tree > .git/seen\n"
              "git diff-files --name-only >> .git/seen\n"
              "git var GIT_EDITOR >> .git/seen\n"
              "git rev-parse --sq-quote \"$1\" >> .git/seen\n"
              "git diff --quiet && exit 3\n");
  for ([[maybe_unused]] const int title : {1, 2}) {
    write_file(folder.path() + "/.git/pickygit/hook.index.lock", "left by a stopped hook");
    const Result<GitCommand> hook = message_hook(repo, tree, message_file);
    REQUIRE(hook);
    CHECK(hook->env ==
          std::vector<std::string>{
              "GIT_INDEX_FILE=" + repo.git.folder + "/.git/pickygit/hook.index", "GIT_EDITOR=:"});
    CHECK(ran(*hook, folder.path()) == Ran{3, "", ""});
    CHECK(file_text(folder.path() + "/.git/seen") ==
          tree + "\n" + changed + "\n:\n '" + message_file + "'\n");
  }
  CHECK(said(folder.path(), {"write-tree"}) == staged);
  remove_file(folder.path() + "/.git/hooks/commit-msg");
  CHECK(ran(message_hook(repo, tree, message_file).value_or(GitCommand{}), folder.path()) ==
        Ran{0, "", ""});
}

TEST_CASE("the commit-msg hook runs on a branch without a commit or an index") {
  const Folder folder = empty_repo();
  write_file(folder.path() + "/a", "x\n");
  const std::string tree = change_in(folder.path()).tree;
  make_script(folder.path() + "/.git/hooks/commit-msg", "#!/bin/sh\ngit write-tree > .git/seen\n");
  const Result<GitCommand> hook = message_hook(repo_of(folder.path()), tree, message_file);
  REQUIRE(hook);
  CHECK(ran(*hook, folder.path()) == Ran{0, "", ""});
  CHECK(file_text(folder.path() + "/.git/seen") == tree + "\n");
  CHECK(!path_exists(folder.path() + "/.git/index"));
  CHECK(usage_error(message_hook(repo_of(folder.path()), std::string(40, '1'), message_file))
            .starts_with("git read-tree failed: fatal: "));
}
}
