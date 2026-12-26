#include <doctest/doctest.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/title/history.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
constexpr std::string_view hono_early = "265a90eb18737dcb8ac1bdb75c38313c238858f1";

Repo repo_in(const std::string& folder) {
  const Result<Repo> repo = find_repo(git_in(folder));
  CHECK(repo);
  return repo.value_or(Repo{});
}

History history_in(const std::string& folder) {
  const Repo repo = repo_in(folder);
  const Result<History> history = read_change(repo).and_then(
      [&repo](const Uncommitted& change) { return read_history(repo, change); });
  CHECK(history);
  return history.value_or(History{});
}

Folder early_hono() {
  Folder folder = temp_folder();
  CHECK(run_git(folder.path(), {"clone", "-q", "--shared", "--no-checkout", "-c",
                                "core.autocrlf=false", corpus_folder() + "/hono.git", "."})
            .status == 0);
  CHECK(run_git(folder.path(), {"checkout", "-q", "--detach", std::string(hono_early)}).status ==
        0);
  return folder;
}

std::string commit_of(std::string_view message, std::string_view extra = {}) {
  return "commit refs/heads/main\ncommitter Pickygit <pickygit@example.com> 1700000000 +0000\n" +
         std::string(extra) + "data " + std::to_string(message.size()) + "\n" +
         std::string(message) + "\n";
}

bool commitlint_with(const Repo& repo, const std::string& entries) {
  const Ran tree = run_git(repo.git.folder, {"mktree"}, entries);
  CHECK(tree.status == 0);
  const std::string id = tree.out.substr(0, tree.out.size() - 1);
  const Result<History> history =
      read_history(repo, Uncommitted{.base = id, .tree = id, .diff = {}, .branch = {}});
  CHECK(history);
  return history.value_or(History{}).commitlint;
}
}

TEST_CASE("a real change's history is its base's last 300 subjects with their files") {
  const Folder clone = temp_folder();
  CHECK(run_git(clone.path(),
                {"clone", "-q", "--shared", "--no-checkout", corpus_folder() + "/hono.git", "."})
            .status == 0);
  const History history = real_history("hono", clone.path());
  REQUIRE(history.commits.size() == 300);
  CHECK(history.commits.front() ==
        Logged{.subject = "fix(client): skip undefined values in form data serialization (#4732)",
               .files = {"src/client/client.test.ts", "src/client/client.ts"}});
  CHECK(history.commits.back() ==
        Logged{.subject = "fix(client): correct inferring empty object `c.json({})` (#3873)",
               .files = {"src/client/client.test.ts", "src/client/types.ts"}});
  CHECK(!history.commitlint);
  CHECK(history.template_line.empty());
  CHECK(run_git(clone.path(), {"config", "log.showSignature", "true"}).status == 0);
  CHECK(real_history("hono", clone.path()) == history);
}

TEST_CASE("the user's log and diff settings change no subject and no file") {
  const Folder repo = early_hono();
  write_file(repo.path() + "/order.txt", "src/*\n*\n");
  for (const auto& [name, value] :
       std::array<std::pair<std::string, std::string>, 9>{{{"log.showRoot", "false"},
                                                           {"diff.renames", "copies"},
                                                           {"diff.orderFile", "order.txt"},
                                                           {"diff.relative", "true"},
                                                           {"diff.noprefix", "true"},
                                                           {"diff.ignoreSubmodules", "all"},
                                                           {"color.ui", "always"},
                                                           {"format.pretty", "fuller"},
                                                           {"i18n.logOutputEncoding", "UTF-16"}}}) {
    CHECK(run_git(repo.path(), {"config", name, value}).status == 0);
  }
  const History history = history_in(repo.path());
  REQUIRE(history.commits.size() == 40);
  CHECK(history.commits[1] == Logged{.subject = "fixed some",
                                     .files = {"benchmark/hono/.gitignore",
                                               "benchmark/hono/worker/script.js", "src/node.js"}});
  CHECK(history.commits[19] ==
        Logged{.subject = "Support Middleware",
               .files = {"example/basic/index.js", "src/hono.js", "src/hono.test.js", "src/node.js",
                         "src/router.test.js"}});
  CHECK(history.commits[39].subject == "Initial commit");
  CHECK(history.commits[39].files.size() == 3);
  CHECK(history.commits[39].files.front() == ".gitignore");
  CHECK(history.commits[39].files.back() == "package.json");
}

TEST_CASE("an unborn branch has no history") {
  const Folder repo = fixture("states/unborn");
  CHECK(history_in(repo.path()) == History{});
}

TEST_CASE("subjects that are not utf-8 are escaped, and an empty commit touches no file") {
  const Folder repo =
      fixture_from(commit_of("fix(caf\xE9): raw") + "M 100644 inline a.txt\ndata 2\na\n" +
                   commit_of("fix(caf\xE9): latin", "encoding ISO-8859-1\n") + commit_of("next") +
                   "M 100644 inline a.txt\ndata 2\nb\n");
  CHECK(history_in(repo.path()).commits ==
        std::vector<Logged>{{.subject = "fix(caf\xC3\xA9): latin", .files = {}},
                            {.subject = "fix(caf\\xE9): raw", .files = {"a.txt"}}});
}

TEST_CASE("commit.template is read from the top folder, its first line that isn't a comment") {
  const Folder folder = fixture("states/basic");
  const Repo top = repo_in(folder.path());
  const Result<Uncommitted> change = read_change(top);
  REQUIRE(change);
  const auto line = [&change](const Repo& repo) {
    const Result<History> history = read_history(repo, *change);
    CHECK(history);
    return history.value_or(History{}).template_line;
  };
  write_file(folder.path() + "/--get", "feat: a file named like an option\n");
  CHECK(line(top).empty());
  CHECK(run_git(folder.path(), {"config", "commit.template", "tpl.txt"}).status == 0);
  const Repo sub = repo_in(folder.path() + "/sub");
  CHECK(line(sub).empty());
  write_file(folder.path() + "/tpl.txt", "# fill this in\nfeat(x): y\n\nmore\n");
  CHECK(line(sub) == "feat(x): y");
}

TEST_CASE("commitlint's 16 config names count, and no near miss") {
  for (const std::string_view name :
       {".commitlintrc", ".commitlintrc.json", ".commitlintrc.yaml", ".commitlintrc.yml",
        ".commitlintrc.js", ".commitlintrc.cjs", ".commitlintrc.mjs", ".commitlintrc.ts",
        ".commitlintrc.cts", ".commitlintrc.mts", "commitlint.config.js", "commitlint.config.cjs",
        "commitlint.config.mjs", "commitlint.config.ts", "commitlint.config.cts",
        "commitlint.config.mts"}) {
    CAPTURE(name);
    CHECK(history_detail::names_commitlint(name));
  }
  for (const std::string_view name :
       {".commitlintrc.toml", "commitlint.config.json", "commitlint.config", "package.json", ""}) {
    CAPTURE(name);
    CHECK(!history_detail::names_commitlint(name));
  }
}

TEST_CASE("a commitlint config counts at the root of the planned tree only") {
  const Folder folder = fixture("states/unborn");
  const Repo repo = repo_in(folder.path());
  const std::string blob =
      "100644 blob " +
      run_git(folder.path(), {"hash-object", "-w", "--stdin"}, "{}\n").out.substr(0, 40) + "\t";
  CHECK(commitlint_with(repo, blob + "a.txt\n" + blob + "commitlint.config.ts\n"));
  const Ran sub = run_git(folder.path(), {"mktree"}, blob + ".commitlintrc\n");
  CHECK(!commitlint_with(repo,
                         blob + "a.txt\n" + "040000 tree " + sub.out.substr(0, 40) + "\tsub\n"));
}
}
