#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/title/title.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/change/change_in.hpp"
#include "git/env.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
Repo repo_in(const std::string& folder) {
  const Result<Repo> repo = find_repo(git_in(folder));
  CHECK(repo);
  return repo.value_or(Repo{});
}

History history_in(const std::string& folder) {
  const Result<History> history = read_history(repo_in(folder), change_in(folder));
  CHECK(history);
  return history.value_or(History{});
}

Folder early_hono() { return real_repo("hono", "265a90eb18737dcb8ac1bdb75c38313c238858f1"); }

std::string commit_of(std::string_view message, std::string_view extra = {}) {
  return "commit refs/heads/main\ncommitter Pickygit <pickygit@example.com> 1700000000 +0000\n" +
         std::string(extra) + "data " + std::to_string(message.size()) + "\n" +
         std::string(message) + "\n";
}

std::string blob_entry(const std::string& folder) {
  return "100644 blob " +
         run_git(folder, {"hash-object", "-w", "--stdin"}, "{}\n").out.substr(0, 40) + "\t";
}

bool commitlint_with(const Repo& repo, const std::string& entries) {
  const Ran tree = run_git(repo.git.folder, {"mktree"}, entries);
  CHECK(tree.status == 0);
  const std::string id = tree.out.substr(0, tree.out.size() - 1);
  const Result<History> history = read_history(
      repo, Uncommitted{.base = id, .tree = id, .diff = {}, .branch = {}, .unborn = true});
  CHECK(history);
  return history.value_or(History{}).commitlint;
}
}

TEST_CASE("a real change's history is its base's last 300 subjects with their files") {
  const Folder clone = temp_folder();
  CHECK(run_git(clone.path(),
                {"clone", "-q", "--shared", "--no-checkout", corpus_folder() + "/hono.git", "."})
            .status == 0);
  const History history = real_history("hono", "92a154668f..e5918fd32b", clone.path());
  REQUIRE(history.commits.size() == 300);
  CHECK(history.commits.front() ==
        Logged{.subject = "fix(ssg): generate files for routes with a regexp param (#5825)",
               .files = {"src/helper/ssg/ssg.test.tsx", "src/helper/ssg/ssg.ts",
                         "src/helper/ssg/utils.ts"}});
  CHECK(history.commits.back() ==
        Logged{.subject = "fix(request): drop stale content length for cloned FormData (#5282)",
               .files = {"src/request.test.ts", "src/request.ts"}});
  CHECK(!history.commitlint);
  CHECK(history.template_line.empty());
  CHECK(run_git(clone.path(), {"config", "log.showSignature", "true"}).status == 0);
  CHECK(real_history("hono", "92a154668f..e5918fd32b", clone.path()) == history);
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

TEST_CASE("an unborn branch has no history, and its log is not read") {
  const Folder traced = temp_folder();
  const std::string trace = traced.path() + "/trace.txt";
  const auto logged = [&trace](const Folder& repo) {
    CHECK(set_variable("GIT_TRACE", trace));
    const History history = history_in(repo.path());
    CHECK(remove_variable("GIT_TRACE"));
    return std::pair{history.commits.size(), file_text(trace).contains("--format=%x01%s")};
  };
  CHECK(logged(fixture("states/unborn")) == std::pair{std::size_t{0}, false});
  CHECK(logged(early_hono()) == std::pair{std::size_t{40}, true});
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
  const Folder folder = early_hono();
  const Repo top = repo_in(folder.path());
  const Uncommitted change = change_in(folder.path());
  const auto line = [&change](const Repo& repo) {
    const Result<History> history = read_history(repo, change);
    CHECK(history);
    return history.value_or(History{}).template_line;
  };
  write_file(folder.path() + "/--get", "feat: a file named like an option\n");
  CHECK(line(top).empty());
  CHECK(run_git(folder.path(), {"config", "commit.template", "tpl.txt"}).status == 0);
  const Repo sub = repo_in(folder.path() + "/src");
  CHECK(line(sub).empty());
  write_file(folder.path() + "/tpl.txt", "# fill this in\nfeat(x): y\n\nmore\n");
  CHECK(line(sub) == "feat(x): y");
  CHECK(run_git(folder.path(), {"config", "commit.template", "~nouser_zz/tpl.txt"}).status == 0);
  CHECK(line(sub).empty());
}

TEST_CASE("commitlint's 16 config names count at the root of the planned tree, and no near miss") {
  const Folder folder = fixture("states/unborn");
  const Repo repo = repo_in(folder.path());
  const std::string blob = blob_entry(folder.path());
  for (const std::string name :
       {".commitlintrc", ".commitlintrc.json", ".commitlintrc.yaml", ".commitlintrc.yml",
        ".commitlintrc.js", ".commitlintrc.cjs", ".commitlintrc.mjs", ".commitlintrc.ts",
        ".commitlintrc.cts", ".commitlintrc.mts", "commitlint.config.js", "commitlint.config.cjs",
        "commitlint.config.mjs", "commitlint.config.ts", "commitlint.config.cts",
        "commitlint.config.mts"}) {
    CAPTURE(name);
    CHECK(commitlint_with(repo, blob + "a.txt\n" + blob + name + "\n"));
  }
  CHECK(!commitlint_with(repo, blob + ".commitlintrc.toml\n" + blob + "commitlint.config.json\n" +
                                   blob + "commitlint.config\n" + blob + "package.json\n"));
  const Ran sub = run_git(folder.path(), {"mktree"}, blob + ".commitlintrc\n");
  CHECK(!commitlint_with(repo,
                         blob + "a.txt\n" + "040000 tree " + sub.out.substr(0, 40) + "\tsub\n"));
}
}
