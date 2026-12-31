#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/change/change_in.hpp"
#include "git/change/cobra.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
constexpr std::string_view empty_tree = "4b825dc642cb6eb9a060e54bf8d69288fbee4904";

std::vector<std::string> paths(const Uncommitted& change) {
  std::vector<std::string> found{};
  for (const auto line : std::views::split(change.diff, '\n')) {
    const std::string_view text(line.begin(), line.end());
    if (text.starts_with("diff --git ")) {
      found.emplace_back(text.substr(text.rfind(" b/") + 3));
    }
  }
  return found;
}

std::vector<std::string> rows(const std::vector<FileDiff>& files,
                              const std::vector<FileText>& texts) {
  std::vector<std::string> seen{};
  for (std::size_t at = 0; at < files.size() && at < texts.size(); ++at) {
    const FileText& text = texts[at];
    seen.push_back(files[at].new_path + "|" + text.filter + "|" + text.old_text + "|" +
                   text.new_text + "|" + std::to_string(text.new_bytes) +
                   (text.binary ? "|binary" : "") +
                   (is_link(text.raw[0]) || is_link(text.raw[1]) ? "|link" : ""));
  }
  return seen;
}
}

TEST_CASE("a real change gives HEAD, the tree of the files, the exact diff and the branch") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(run_git(repo.path(), {"checkout", "-q", "-b", "main"}).status == 0);
  const Uncommitted change = change_in(repo.path());
  CHECK(change.base == "db3ddb5cf4968b320ea21f6ee5c2d2202a2e7b22");
  CHECK(change.tree == "2b02cf308a7b88e172b3e50f609fc32a3aa9bbce");
  CHECK(change.diff == cobra_diff());
  CHECK(change.branch == "main");
  CHECK(change_in(repo.path()).diff == cobra_diff());
}

TEST_CASE("the diff stays the same whatever the repo's diff settings") {
  const Folder repo = real_change("flask", "65b0eef303..b17bb9ed56");
  CHECK(run_git(repo.path(), {"init", "-q", "sub"}).status == 0);
  CHECK(run_git(repo.path() + "/sub", {"commit", "-q", "--allow-empty", "-m", "sub"}).status == 0);
  const std::string plain = change_in(repo.path()).diff;
  CHECK(plain.contains("\n+Subproject commit "));
  const std::vector<std::vector<std::string>> settings{{"diff.noprefix", "true"},
                                                       {"diff.algorithm", "minimal"},
                                                       {"diff.context", "1"},
                                                       {"color.ui", "always"},
                                                       {"diff.external", "false"},
                                                       {"core.quotePath", "true"},
                                                       {"diff.suppressBlankEmpty", "true"},
                                                       {"diff.interHunkContext", "10"},
                                                       {"diff.indentHeuristic", "false"},
                                                       {"diff.mnemonicPrefix", "true"},
                                                       {"diff.renames", "false"},
                                                       {"diff.renameLimit", "1"},
                                                       {"diff.submodule", "log"},
                                                       {"diff.ignoreSubmodules", "all"},
                                                       {"diff.pg.textconv", "false"},
                                                       {"diff.orderFile", ".git/order"}};
  for (const std::vector<std::string>& setting : settings) {
    CHECK(run_git(repo.path(), {"config", setting[0], setting[1]}).status == 0);
  }
  write_file(repo.path() + "/.git/info/attributes", "* diff=pg\n");
  write_file(repo.path() + "/.git/order", "tox.ini\n");
  CHECK(change_in(repo.path()).diff == plain);
}

TEST_CASE("the user's staging stays as it is, even with GIT_INDEX_FILE set as a hook has it") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(run_git(repo.path(), {"add", ".github/workflows/test.yml"}).status == 0);
  const std::string staged = run_git(repo.path(), {"diff", "--cached"}).out;
  CHECK(staged ==
        "diff --git a/.github/workflows/test.yml b/.github/workflows/test.yml\n"
        "index 2904bf0..f6a3111 100644\n"
        "--- a/.github/workflows/test.yml\n"
        "+++ b/.github/workflows/test.yml\n"
        "@@ -47,7 +47,7 @@ jobs:\n"
        "           check-latest: true\n"
        "           cache: true\n"
        " \n"
        "-      - uses: golangci/golangci-lint-action@v4.0.0\n"
        "+      - uses: golangci/golangci-lint-action@v8.0.0\n"
        "         with:\n"
        "           version: latest\n"
        "           args: --verbose\n");
  CHECK(change_in(repo.path()).diff == cobra_diff());
  CHECK(run_git(repo.path(), {"diff", "--cached"}).out == staged);
  CHECK(set_environment("GIT_INDEX_FILE", repo.path() + "/.git/index"));
  CHECK(change_in(repo.path()).diff == cobra_diff());
  CHECK(remove_environment("GIT_INDEX_FILE"));
  CHECK(run_git(repo.path(), {"diff", "--cached"}).out == staged);
}

TEST_CASE("the index's skip-worktree, assume-unchanged and forced entries are kept") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(run_git(repo.path(), {"update-index", "--skip-worktree", "completions.go"}).status == 0);
  CHECK(
      run_git(repo.path(), {"update-index", "--assume-unchanged", "completions_test.go"}).status ==
      0);
  std::vector<std::string> kept{".github/workflows/test.yml",
                                ".golangci.yml",
                                "command_test.go",
                                "doc/man_docs.go",
                                "doc/md_docs.go",
                                "doc/rest_docs.go",
                                "doc/yaml_docs.go"};
  CHECK(paths(change_in(repo.path())) == kept);
  write_file(repo.path() + "/cobra.test", "");
  CHECK(run_git(repo.path(), {"add", "-f", "cobra.test"}).status == 0);
  const std::string index = repo.path() + "/.git/index";
  set_file_time(index, file_time(index) - 30 * 24 * 60 * 60);
  kept.insert(kept.begin() + 2, "cobra.test");
  CHECK(paths(change_in(repo.path())) == kept);
  remove_file(index);
  CHECK(change_in(repo.path()).diff == cobra_diff());
}

TEST_CASE("an edit in the tick of the user's last git add is seen, as the whole diff") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string file = repo.path() + "/.github/workflows/test.yml";
  CHECK(run_git(repo.path(), {"config", "core.trustctime", "false"}).status == 0);
  CHECK(run_git(repo.path(), {"config", "core.checkStat", "minimal"}).status == 0);
  std::string text = file_text(file);
  set_file_time(file, file_time(file) - 30 * 24 * 60 * 60);
  CHECK(run_git(repo.path(), {"add", ".github/workflows/test.yml"}).status == 0);
  const auto staged = file_time(file);
  text.replace(text.find("v8.0.0"), 6, "V8.0.0");
  write_file(file, text);
  set_file_time(file, staged);
  set_file_time(repo.path() + "/.git/index", staged);
  CHECK(change_in(repo.path()).diff == shouted_cobra_diff());
}

TEST_CASE("a new repo with a file and no index yet gives the file as new") {
  const Folder repo = temp_folder();
  CHECK(run_git(repo.path(), {"init", "-q"}).status == 0);
  write_file(repo.path() + "/a.txt", "a\n");
  const Uncommitted change = change_in(repo.path());
  CHECK(change.base == empty_tree);
  CHECK(change.diff ==
        "diff --git a/a.txt b/a.txt\n"
        "new file mode 100644\n"
        "index 0000000000000000000000000000000000000000..78981922613b2afb6025042ff6bd878ac1994e85\n"
        "--- /dev/null\n"
        "+++ b/a.txt\n"
        "@@ -0,0 +1 @@\n"
        "+a\n");
}

TEST_CASE("states/unborn gives the empty tree as base, and its files as new") {
  const Folder repo = fixture("states/unborn");
  const Uncommitted change = change_in(repo.path());
  CHECK(change.base == empty_tree);
  CHECK(change.tree == "972b5b8f25e6b64dc9a3033af8cb531ff783879a");
  CHECK(change.diff ==
        "diff --git a/a.txt b/a.txt\n"
        "new file mode 100644\n"
        "index 0000000000000000000000000000000000000000..78981922613b2afb6025042ff6bd878ac1994e85\n"
        "--- /dev/null\n"
        "+++ b/a.txt\n"
        "@@ -0,0 +1 @@\n"
        "+a\n"
        "diff --git a/sub/b.txt b/sub/b.txt\n"
        "new file mode 100644\n"
        "index 0000000000000000000000000000000000000000..61780798228d17af2d34fce4cfbdf35556832472\n"
        "--- /dev/null\n"
        "+++ b/sub/b.txt\n"
        "@@ -0,0 +1 @@\n"
        "+b\n");
  CHECK(change.branch == "main");
}

TEST_CASE("a detached HEAD gives no branch") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(change_in(repo.path()).branch == std::nullopt);
}

TEST_CASE("a sha256 repo's base, tree and diffs are whole") {
  const Folder repo = temp_folder();
  CHECK(run_git(repo.path(), {"init", "-q", "--object-format=sha256"}).status == 0);
  write_file(repo.path() + "/a.txt", "a\n");
  const Uncommitted unborn = change_in(repo.path());
  CHECK(unborn.base == "6ef19b41225c5369f1c104d45d8d85efa9b057b53b14b4b9b939dd74decc5321");
  CHECK(unborn.tree == "0fa2324d874106a290cb1ca6bd44787d02400bd429a1fe7fc6774d612b1b4a3c");
  CHECK(unborn.diff ==
        "diff --git a/a.txt b/a.txt\n"
        "new file mode 100644\n"
        "index 0000000000000000000000000000000000000000000000000000000000000000.."
        "f8625e43f9e04f24291f77cdbe4c71b3c2a3b0003f60419b3ed06a058d766c8b\n"
        "--- /dev/null\n"
        "+++ b/a.txt\n"
        "@@ -0,0 +1 @@\n"
        "+a\n");
  CHECK(run_git(repo.path(), {"add", "a.txt"}).status == 0);
  CHECK(run_git(repo.path(), {"commit", "-q", "-m", "a"}).status == 0);
  write_file(repo.path() + "/a.txt", "b\n");
  const Uncommitted change = change_in(repo.path());
  CHECK(change.base + "\n" == run_git(repo.path(), {"rev-parse", "HEAD"}).out);
  CHECK(change.tree == "6be3e92c6f3e7c74b2c6b1e1e7ae80307c3884eec0ea5a971e45bd17fc80c87e");
  CHECK(change.diff ==
        "diff --git a/a.txt b/a.txt\n"
        "index f8625e43f9e04f24291f77cdbe4c71b3c2a3b0003f60419b3ed06a058d766c8b.."
        "9b69d308c97f2c5933fdd0e8ce04acce91c09cb969e36a1f86756fc5a5d3323a 100644\n"
        "--- a/a.txt\n"
        "+++ b/a.txt\n"
        "@@ -1 +1 @@\n"
        "-a\n"
        "+b\n");
}

TEST_CASE("a linked worktree's change is read through files under its own git dir") {
  const Folder origin = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder linked = temp_folder();
  CHECK(run_git(origin.path(), {"worktree", "add", "-q", "--detach", linked.path()}).status == 0);
  for (const std::string name : {".github/workflows/test.yml", ".golangci.yml", "command_test.go",
                                 "completions.go", "completions_test.go", "doc/man_docs.go",
                                 "doc/md_docs.go", "doc/rest_docs.go", "doc/yaml_docs.go"}) {
    write_file(linked.path() + "/" + name, file_text(origin.path() + "/" + name));
  }
  const Repo repo = find_repo(git_in(linked.path())).value_or(Repo{});
  CHECK(read_change(repo).value_or(Uncommitted{}).diff == cobra_diff());
  const std::string listed = run_git(linked.path(), {"ls-files"}).out;
  CHECK(std::ranges::count(listed, '\n') == 66);
  const std::string pickygit = repo.git_dir + "/pickygit/";
  CHECK(set_environment("GIT_INDEX_FILE", pickygit + names_in(pickygit).front()));
  CHECK(run_git(linked.path(), {"ls-files"}).out == listed);
  CHECK(remove_environment("GIT_INDEX_FILE"));
}

TEST_CASE("a pickygit folder that cannot be written gives the path and the reason") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  write_file(folder.path() + "/.git/pickygit", "");
  CHECK(usage_error(read_change(find_repo(git_in(folder.path())).value_or(Repo{}))) ==
        "cannot write .git/pickygit: " + directory_error(folder.path() + "/.git/pickygit"));
}

TEST_CASE("an opening deletes what earlier ones left of their index copies, and nothing else") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string pickygit = folder.path() + "/.git/pickygit/";
  for (const std::string name : {"files.index", "files.7.index", "files.7.index.lock",
                                 "files.folder/keep", "filesystem", "my.files.index"}) {
    write_file(pickygit + name, "left");
  }
  remove_file(pickygit + "files.folder/keep");
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  for (const int opening : {1, 2}) {
    CAPTURE(opening);
    CHECK(read_change(repo).value_or(Uncommitted{}).diff == cobra_diff());
    std::vector<std::string> names = names_in(pickygit);
    std::ranges::transform(names, names.begin(), unnumbered);
    CHECK(names == std::vector<std::string>{"files.index", "files.index.log", "files.folder",
                                            "filesystem", "my.files.index"});
  }
}

TEST_CASE("from a subfolder, an unwritable pickygit folder names the absolute git dir") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  write_file(folder.path() + "/.git/pickygit", "");
  const std::string git_dir = run_git(folder.path() + "/doc", {"rev-parse", "--git-dir"}).out;
  CHECK(git_dir != ".git\n");
  CHECK(usage_error(read_change(find_repo(git_in(folder.path() + "/doc")).value_or(Repo{}))) ==
        "cannot write " + git_dir.substr(0, git_dir.size() - 1) +
            "/pickygit: " + directory_error(folder.path() + "/.git/pickygit"));
}

TEST_CASE("a user's index that cannot be read gives the copy's path and the reason") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const std::string index = folder.path() + "/.git/index";
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  remove_file(index);
  link_file("index", index);
  CHECK(unnumbered(usage_error(read_change(repo))) ==
        "cannot write .git/pickygit/files.index: " +
            copy_error(index, folder.path() + "/.git/pickygit/copy"));
}

TEST_CASE("each changed file's texts, size, kind and filter attribute are read") {
  const Folder folder = fixture("states/binary");
  CHECK(run_git(folder.path(), {"config", "core.fileMode", "false"}).status == 0);
  CHECK(run_git(folder.path(), {"update-index", "--chmod=+x", "run.sh", "same.bin"}).status == 0);
  CHECK(run_git(folder.path(), {"config", "diff.renames", "false"}).status == 0);
  CHECK(run_git(folder.path(), {"config", "diff.renameLimit", "1"}).status == 0);
  write_file(folder.path() + "/.git/info/attributes", "edit.txt filter=\n");
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change = read_change(repo).value_or(Uncommitted{});
  CHECK(change.diff.contains("\nBinary files /dev/null and b/image.bin differ\n"));
  const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
  CHECK(rows(files, read_files(repo, change, files).value_or(std::vector<FileText>{})) ==
        std::vector<std::string>{
            "add.txt|unspecified||added\n|6", "doc.lfs|lfs||plain\n|6", "edit.txt||a\nb\n|a\nB\n|4",
            "gone-link|unspecified|target||0|link", "gone.txt|unspecified|gone\n||0",
            "image.bin|unspecified|||10|binary",
            "moved.txt|unspecified|same\ntext\n|same\ntext\n|10", "new.bin|unspecified|||6|binary",
            "renamed.txt|unspecified|1\n2\n3\n4\n5\n|1\n2\n3\n4\nfive\n|13",
            "run.sh|unspecified|echo\n|echo\n|5", "same.bin|unspecified|||4|binary"});
}

TEST_CASE("a submodule's commits are not read as file texts") {
  const Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const auto id = [&folder](const std::string& revision) {
    const std::string out = run_git(folder.path(), {"rev-parse", revision}).out;
    return out.substr(0, out.size() - 1);
  };
  CHECK(run_git(folder.path(), {"commit", "-q", "-a", "-m", "edit"}).status == 0);
  const std::string first = id("HEAD~1");
  const std::string second = id("HEAD");
  CHECK(
      run_git(folder.path(), {"update-index", "--add", "--cacheinfo", "160000," + first + ",gone"})
          .status == 0);
  CHECK(run_git(folder.path(), {"commit", "-q", "-m", "gitlink"}).status == 0);
  CHECK(run_git(folder.path(), {"rm", "-q", "--cached", "gone"}).status == 0);
  CHECK(run_git(folder.path(),
                {"update-index", "--add", "--cacheinfo", "160000," + second + ",added"})
            .status == 0);
  write_file(folder.path() + "/added/keep", "");
  remove_file(folder.path() + "/added/keep");
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const Uncommitted change = read_change(repo).value_or(Uncommitted{});
  const std::string zeros(40, '0');
  CHECK(change.diff ==
        "diff --git a/added b/added\nnew file mode 160000\nindex " + zeros + ".." + second +
            "\n--- /dev/null\n+++ b/added\n@@ -0,0 +1 @@\n+Subproject commit " + second +
            "\ndiff --git a/gone b/gone\ndeleted file mode 160000\nindex " + first + ".." + zeros +
            "\n--- a/gone\n+++ /dev/null\n@@ -1 +0,0 @@\n-Subproject commit " + first + "\n");
  const std::vector<FileDiff> files = parse_diff(change.diff).value_or(std::vector<FileDiff>{});
  CHECK(rows(files, read_files(repo, change, files).value_or(std::vector<FileText>{})) ==
        std::vector<std::string>{"added|unspecified|||0|link", "gone|unspecified|||0|link"});
}
}
