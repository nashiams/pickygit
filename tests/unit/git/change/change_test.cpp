#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/env.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
constexpr std::string_view change_diff =
    "diff --git a/a.txt b/a.txt\n"
    "index f7ee4a7501fe233806c5be3aee228a386629b5b7..51f4c5e94b01f302c90aba95f2a9c1e653ab16b7 "
    "100644\n"
    "--- a/a.txt\n"
    "+++ b/a.txt\n"
    "@@ -1,5 +1,5 @@\n"
    " 1\n-2\n+two\n 3\n \n 5\n"
    "@@ -12,7 +12,7 @@\n"
    " 12\n 13\n 14\n-15\n+fifteen\n 16\n 17\n 18\n"
    "diff --git a/algo.txt b/algo.txt\n"
    "index 806cb93a88eefb6c4889c27d8c2d49624a2bd7a2..acd0b7d7f8bc4df01062133dff3a2227d43b61a5 "
    "100644\n"
    "--- a/algo.txt\n"
    "+++ b/algo.txt\n"
    "@@ -1,6 +1,5 @@\n"
    "-d\n-b\n-a\n c\n b\n a\n+c\n+a\n"
    "diff --git a/caf\xc3\xa9.txt b/caf\xc3\xa9.txt\n"
    "index 587be6b4c3f93f93c489c0111bba5596147a26cb..975fbec8256d3e8a3797e7a3611380f27c49f4ac "
    "100644\n"
    "--- a/caf\xc3\xa9.txt\n"
    "+++ b/caf\xc3\xa9.txt\n"
    "@@ -1 +1 @@\n"
    "-x\n+y\n"
    "diff --git a/two.txt b/dos.txt\n"
    "similarity index 87%\n"
    "rename from two.txt\n"
    "rename to dos.txt\n"
    "index 5449ef791486b9be2134d37e1bc02a23d355e94b..84b9767d13c7aa9c3f5c6883fbe52e8c0eee1604 "
    "100644\n"
    "--- a/two.txt\n"
    "+++ b/dos.txt\n"
    "@@ -7,4 +7,4 @@ row 6\n"
    " row 7\n row 8\n row 9\n-row 10\n+row ten\n"
    "diff --git a/indent.txt b/indent.txt\n"
    "index aa2434ecc5e4f2d1b27ec0c8da6e3bc221df8c06..e08ac57bba83a5bdb6a913aac13eecb079ca517e "
    "100644\n"
    "--- a/indent.txt\n"
    "+++ b/indent.txt\n"
    "@@ -1,4 +1,8 @@\n"
    " \n+}\n+h\n+f {\n+\n }\n h\n h\n"
    "diff --git a/new.txt b/new.txt\n"
    "new file mode 100644\n"
    "index 0000000000000000000000000000000000000000..3e757656cf36eca53338e520d134963a44f793f8\n"
    "--- /dev/null\n"
    "+++ b/new.txt\n"
    "@@ -0,0 +1 @@\n"
    "+new\n"
    "diff --git a/one.txt b/uno.txt\n"
    "similarity index 87%\n"
    "rename from one.txt\n"
    "rename to uno.txt\n"
    "index fa2da6e55caa540725b55c04d13f1e42b4c725ce..c02d574c385274b40836771f749de29dc12141ba "
    "100644\n"
    "--- a/one.txt\n"
    "+++ b/uno.txt\n"
    "@@ -7,4 +7,4 @@ line 6\n"
    " line 7\n line 8\n line 9\n-line 10\n+line ten\n";

constexpr std::string_view empty_tree = "4b825dc642cb6eb9a060e54bf8d69288fbee4904";

Uncommitted change_in(const std::string& folder) {
  const Result<Repo> repo = find_repo(git_in(folder));
  CHECK(repo);
  const Result<Uncommitted> change = read_change(repo.value_or(Repo{}));
  CHECK(change);
  return change.value_or(Uncommitted{});
}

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
                   (text.binary ? "|binary" : "") + (text.link ? "|link" : ""));
  }
  return seen;
}
}

TEST_CASE("states/change gives HEAD, the tree of the files, the exact diff and the branch") {
  const Folder repo = fixture("states/change");
  const Uncommitted change = change_in(repo.path());
  CHECK(change.base == "810902b48f38a376720d5a772e726574c99e8d6b");
  CHECK(change.tree == "91e655f8d2482697bfaa3459b9279e11743a81e6");
  CHECK(change.diff == change_diff);
  CHECK(change.branch == "main");
  CHECK(change_in(repo.path()).diff == change_diff);
}

TEST_CASE("the diff stays the same whatever the repo's diff settings") {
  const Folder repo = fixture("states/change");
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
  write_file(repo.path() + "/.git/order", "uno.txt\n");
  CHECK(change_in(repo.path()).diff == plain);
}

TEST_CASE("the user's staging stays as it is, even with GIT_INDEX_FILE set as a hook has it") {
  const Folder repo = fixture("states/change");
  CHECK(run_git(repo.path(), {"add", "a.txt"}).status == 0);
  const std::string staged = run_git(repo.path(), {"diff", "--cached"}).out;
  CHECK(staged ==
        "diff --git a/a.txt b/a.txt\n"
        "index f7ee4a7..51f4c5e 100644\n"
        "--- a/a.txt\n"
        "+++ b/a.txt\n"
        "@@ -1,5 +1,5 @@\n"
        " 1\n-2\n+two\n 3\n \n 5\n"
        "@@ -12,7 +12,7 @@\n"
        " 12\n 13\n 14\n-15\n+fifteen\n 16\n 17\n 18\n");
  CHECK(change_in(repo.path()).diff == change_diff);
  CHECK(run_git(repo.path(), {"diff", "--cached"}).out == staged);
  CHECK(set_variable("GIT_INDEX_FILE", repo.path() + "/.git/index"));
  CHECK(change_in(repo.path()).diff == change_diff);
  CHECK(remove_variable("GIT_INDEX_FILE"));
  CHECK(run_git(repo.path(), {"diff", "--cached"}).out == staged);
}

TEST_CASE("the index's skip-worktree, assume-unchanged and forced entries are kept") {
  const Folder repo = fixture("states/change");
  CHECK(run_git(repo.path(), {"update-index", "--skip-worktree", "a.txt"}).status == 0);
  CHECK(run_git(repo.path(), {"update-index", "--assume-unchanged", "caf\xc3\xa9.txt"}).status ==
        0);
  CHECK(paths(change_in(repo.path())) ==
        std::vector<std::string>{"algo.txt", "dos.txt", "indent.txt", "new.txt", "uno.txt"});
  CHECK(run_git(repo.path(), {"add", "-f", "ignored.log"}).status == 0);
  const std::string index = repo.path() + "/.git/index";
  set_file_time(index, file_time(index) - 30 * 24 * 60 * 60);
  CHECK(paths(change_in(repo.path())) == std::vector<std::string>{"algo.txt", "dos.txt",
                                                                  "ignored.log", "indent.txt",
                                                                  "new.txt", "uno.txt"});
  remove_file(index);
  CHECK(change_in(repo.path()).diff == change_diff);
}

TEST_CASE("an edit in the tick of the user's last git add is seen, as the whole diff") {
  const Folder repo = fixture("states/basic");
  const std::string file = repo.path() + "/a.txt";
  CHECK(run_git(repo.path(), {"config", "core.trustctime", "false"}).status == 0);
  CHECK(run_git(repo.path(), {"config", "core.checkStat", "minimal"}).status == 0);
  write_file(file, "1\n2\n3\n4\n5\n6\n7\n8\n9\nten\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n");
  set_file_time(file, file_time(file) - 30 * 24 * 60 * 60);
  CHECK(run_git(repo.path(), {"add", "a.txt"}).status == 0);
  const auto staged = file_time(file);
  write_file(file, "1\n2\n3\n4\n5\n6\n7\n8\n9\nTEN\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n");
  set_file_time(file, staged);
  set_file_time(repo.path() + "/.git/index", staged);
  CHECK(change_in(repo.path()).diff ==
        "diff --git a/a.txt b/a.txt\n"
        "index 0ff3bbb9c8bba2291654cd64067fa417ff54c508..694af388dd14da621ea1ab382eb360e3444f8d45 "
        "100644\n"
        "--- a/a.txt\n"
        "+++ b/a.txt\n"
        "@@ -7,7 +7,7 @@\n"
        " 7\n 8\n 9\n-10\n+TEN\n 11\n 12\n 13\n");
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
  const Folder repo = fixture("states/basic");
  CHECK(run_git(repo.path(), {"checkout", "-q", "--detach"}).status == 0);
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
  const Folder origin = fixture("states/basic");
  const Folder linked = temp_folder();
  CHECK(run_git(origin.path(), {"worktree", "add", "-q", "--detach", linked.path()}).status == 0);
  write_file(linked.path() + "/a.txt",
             "1\n2\n3\n4\n5\n6\n7\n8\n9\nten\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n");
  const Repo repo = find_repo(git_in(linked.path())).value_or(Repo{});
  CHECK(read_change(repo).value_or(Uncommitted{}).diff ==
        "diff --git a/a.txt b/a.txt\n"
        "index 0ff3bbb9c8bba2291654cd64067fa417ff54c508..6c69c71ba46ca288c1a04df59bbbdc8f0d66908f "
        "100644\n"
        "--- a/a.txt\n"
        "+++ b/a.txt\n"
        "@@ -7,7 +7,7 @@\n"
        " 7\n 8\n 9\n-10\n+ten\n 11\n 12\n 13\n");
  CHECK(set_variable("GIT_INDEX_FILE", repo.git_dir + "/pickygit/files.index"));
  CHECK(run_git(linked.path(), {"ls-files"}).out == "a.txt\nsub/b.txt\n");
  CHECK(remove_variable("GIT_INDEX_FILE"));
}

TEST_CASE("a pickygit folder or files.index that cannot be written gives the path and the reason") {
  const Folder folder = fixture("states/basic");
  write_file(folder.path() + "/.git/pickygit", "");
  CHECK(usage_error(read_change(find_repo(git_in(folder.path())).value_or(Repo{}))) ==
        "cannot write .git/pickygit: " + directory_error(folder.path() + "/.git/pickygit"));
  const Folder index = fixture("states/basic");
  write_file(index.path() + "/.git/pickygit/files.index/keep", "");
  CHECK(usage_error(read_change(find_repo(git_in(index.path())).value_or(Repo{}))) ==
        "cannot write .git/pickygit/files.index: " +
            copy_error(index.path() + "/.git/index", index.path() + "/.git/pickygit/files.index"));
}

TEST_CASE("from a subfolder, an unwritable pickygit folder names the absolute git dir") {
  const Folder folder = fixture("states/basic");
  write_file(folder.path() + "/.git/pickygit", "");
  const std::string git_dir = run_git(folder.path() + "/sub", {"rev-parse", "--git-dir"}).out;
  CHECK(git_dir != ".git\n");
  CHECK(usage_error(read_change(find_repo(git_in(folder.path() + "/sub")).value_or(Repo{}))) ==
        "cannot write " + git_dir.substr(0, git_dir.size() - 1) +
            "/pickygit: " + directory_error(folder.path() + "/.git/pickygit"));
}

TEST_CASE("a user's index that cannot be read gives files.index's path and the reason") {
  const Folder folder = fixture("states/basic");
  const std::string index = folder.path() + "/.git/index";
  if (posix()) {
    const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
    remove_file(index);
    link_file("index", index);
    CHECK(usage_error(read_change(repo)) ==
          "cannot write .git/pickygit/files.index: " +
              copy_error(index, folder.path() + "/.git/pickygit/files.index"));
  }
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
  const Folder folder = fixture("states/basic");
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
