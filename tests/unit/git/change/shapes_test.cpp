#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "changes.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/change/change_in.hpp"
#include "git/change/cobra.hpp"

namespace pickygit {
namespace {
Folder committed(const std::vector<std::pair<std::string, std::string>>& files) {
  Folder repo = temp_folder();
  CHECK(run_git(repo.path(), {"init", "-q"}).status == 0);
  for (const auto& [path, text] : files) {
    write_file(repo.path() + "/" + path, text);
  }
  CHECK(run_git(repo.path(), {"add", "-A"}).status == 0);
  CHECK(run_git(repo.path(), {"commit", "-q", "-m", "base"}).status == 0);
  return repo;
}

std::vector<FileDiff> files_in(const std::string& folder) {
  return parse_diff(change_in(folder).diff).value_or(std::vector<FileDiff>{});
}
}

TEST_CASE("a change checked out with crlf line ends reads as the same change") {
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030", "true");
  CHECK(file_text(repo.path() + "/go.mod") ==
        "module github.com/spf13/cobra\r\n\r\ngo 1.15\r\n\r\nrequire (\r\n"
        "\tgithub.com/cpuguy83/go-md2man/v2 v2.0.6\r\n\tgithub.com/inconshreveable/mousetrap "
        "v1.1.0\r\n\tgithub.com/spf13/pflag v1.0.6\r\n\tgopkg.in/yaml.v3 v3.0.1\r\n)\r\n");
  const Uncommitted change = change_in(repo.path());
  CHECK(change.tree == "2b02cf308a7b88e172b3e50f609fc32a3aa9bbce");
  CHECK(change.diff == cobra_diff());
}

TEST_CASE(
    "git's diff of a histogram hunk, a non-ascii path and a lost final newline reads exactly") {
  const Folder repo = committed(
      {{"algo.txt", "d\nb\na\nc\nb\na\n"}, {"end.txt", "a\nb\n"}, {"caf\xc3\xa9.txt", "x\n"}});
  write_file(repo.path() + "/algo.txt", "c\nb\na\nc\na\n");
  write_file(repo.path() + "/end.txt", "a\nb");
  write_file(repo.path() + "/caf\xc3\xa9.txt", "y\n");
  CHECK(change_in(repo.path()).diff ==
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
        "diff --git a/end.txt b/end.txt\n"
        "index 422c2b7ab3b3c668038da977e4e93a5fc623169c..0a207c060e61f3b88eaee0a8cd0696f46fb155eb "
        "100644\n"
        "--- a/end.txt\n"
        "+++ b/end.txt\n"
        "@@ -1,2 +1,2 @@\n"
        " a\n-b\n+b\n"
        "\\ No newline at end of file\n");
  const std::vector<FileDiff> files = files_in(repo.path());
  REQUIRE(files.size() == 3);
  CHECK(files[1].new_path == "caf\xc3\xa9.txt");
  CHECK(files[2] ==
        FileDiff{.old_path = "end.txt",
                 .new_path = "end.txt",
                 .old_mode = "100644",
                 .new_mode = "100644",
                 .old_id = "422c2b7ab3b3c668038da977e4e93a5fc623169c",
                 .new_id = "0a207c060e61f3b88eaee0a8cd0696f46fb155eb",
                 .hunks = {hunk(1, 2, 1, 2, {" a", "-b", "+b", "\\ No newline at end of file"})}});
}

TEST_CASE("git's diff of a mode change, a file turned symlink and quoted paths reads exactly" *
          doctest::skip(!posix())) {
  const Folder repo = committed({{"run.sh", "echo\n"},
                                 {"link", "target\n"},
                                 {"quo\"te.txt", "q\n"},
                                 {"tab\there.txt", "q\n"}});
  CHECK(run_program({"chmod", "+x", "run.sh"}, repo.path()).status == 0);
  remove_file(repo.path() + "/link");
  link_file("target", repo.path() + "/link");
  write_file(repo.path() + "/quo\"te.txt", "r\n");
  write_file(repo.path() + "/tab\there.txt", "r\n");
  const Hunk edit = hunk(1, 1, 1, 1, {"-q", "+r"});
  CHECK(files_in(repo.path()) ==
        std::vector<FileDiff>{
            FileDiff{.old_path = "link",
                     .new_path = "link",
                     .old_mode = "100644",
                     .new_mode = "120000",
                     .old_id = "eb5a316cbd195d26e3f768c7dd8e1b47299e17f8",
                     .new_id = "1de565933b05f74c75ff9a6520af5f9f8a5a2f1d",
                     .hunks = {hunk(1, 1, 0, 0, {"-target"}),
                               hunk(0, 0, 1, 1, {"+target", "\\ No newline at end of file"})}},
            FileDiff{.old_path = "quo\"te.txt",
                     .new_path = "quo\"te.txt",
                     .old_mode = "100644",
                     .new_mode = "100644",
                     .old_id = "bca70f35318f31dd1d1d1d2d2e64c19b880899ff",
                     .new_id = "4286f428e3b19fe84de503916ce0e7dc8deefea1",
                     .hunks = {edit}},
            FileDiff{.old_path = "run.sh",
                     .new_path = "run.sh",
                     .old_mode = "100644",
                     .new_mode = "100755"},
            FileDiff{.old_path = "tab\there.txt",
                     .new_path = "tab\there.txt",
                     .old_mode = "100644",
                     .new_mode = "100644",
                     .old_id = "bca70f35318f31dd1d1d1d2d2e64c19b880899ff",
                     .new_id = "4286f428e3b19fe84de503916ce0e7dc8deefea1",
                     .hunks = {edit}}});
}
}
