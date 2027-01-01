#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/changeset.hpp"
#include "app/session.hpp"
#include "changes.hpp"
#include "core/base.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
std::string pointer(char digit) {
  return "version https://git-lfs.github.com/spec/v1\noid sha256:" + std::string(64, digit) +
         "\nsize 12345\n";
}

Shown shown_in(const std::string& folder) {
  const Session planned = opened(folder);
  return shown(planned.changes().files, planned.saved().plan);
}

void commit_all(const std::string& folder) {
  CHECK(run_git(folder, {"add", "-A"}).status == 0);
  CHECK(run_git(folder, {"commit", "-q", "-m", "more"}).status == 0);
}

std::string commit_header(const std::string& message, const std::string& time) {
  return "commit refs/heads/main\ncommitter Pickygit <pickygit@example.com> " + time +
         " +0000\ndata " + std::to_string(message.size()) + "\n" + message + "\n";
}

std::string inline_file(const std::string& path, const std::string& text) {
  return "M 100644 inline " + path + "\ndata " + std::to_string(text.size()) + "\n" + text + "\n";
}

void set_user_diff_settings(const std::string& folder) {
  for (const auto& [name, value] :
       {std::pair{"diff.renames", "false"}, std::pair{"diff.renameLimit", "1"},
        std::pair{"diff.ignoreSubmodules", "all"}}) {
    CHECK(run_git(folder, {"config", name, value}).status == 0);
  }
}
}

TEST_CASE("rules/mixed plans assets, config, code that shares words, a deletion and a migration") {
  CHECK(shown_in(fixture("rules/mixed").path()) ==
        Shown{"mechanical: assets/icon.png assets/logo.png", "assets/notes.txt",
              "mechanical: fonts/b.woff", "settings.json",
              "src/app.ts src/helper.test.ts src/helper.ts src/old.ts src/tools.ts",
              "src/latest.ts", "db/migrations/002_add_users.sql"});
}

TEST_CASE("a repository that calls its tests specs gets each one beside the file it tests") {
  CHECK(shown_in(fixture("specs").path()) == Shown{"lib/cart.rb", "lib/user.rb spec/user_spec.rb"});
}

TEST_CASE("two runs give the same plan and leave git status as it was") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const std::string status = run_git(repo.path(), {"status", "--porcelain"}).out;
  const Session first = opened(repo.path());
  const Session second = opened(repo.path());
  CHECK(first.saved() == second.saved());
  CHECK(first.changes().branch == std::nullopt);
  CHECK(run_git(repo.path(), {"status", "--porcelain"}).out == status);
}

TEST_CASE("an order file in git's config, there or missing, leaves the plan as it was") {
  const Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  const Session plain = opened(repo.path());
  write_file(repo.path() + "/.git/order.txt", "tests/*\n*\n");
  for (const std::string name : {"order.txt", "missing.txt"}) {
    CHECK(
        run_git(repo.path(), {"config", "diff.orderFile", repo.path() + "/.git/" + name}).status ==
        0);
    const Session ordered = opened(repo.path());
    CHECK(ordered.saved().plan == plain.saved().plan);
    CHECK(shown(ordered.changes().files, ordered.saved().plan) ==
          shown(plain.changes().files, plain.saved().plan));
  }
}

TEST_CASE(
    "the user's LANGUAGE, GIT_INDEX_FILE, GIT_DIFF_OPTS and GIT_FLUSH leave plans as they were") {
  const std::vector<std::pair<std::string, std::string>> rows{{"flask", "514fc6b3e8..7203feabf7"},
                                                              {"cobra", "db3ddb5cf4..c8289c1030"}};
  for (const auto& [name, range] : rows) {
    CAPTURE(name);
    const Folder repo = real_change(name, range);
    const Session clean = opened(repo.path());
    CHECK(set_environment("LANGUAGE", "de"));
    CHECK(set_environment("GIT_INDEX_FILE", repo.path() + "/.git/x"));
    CHECK(set_environment("GIT_DIFF_OPTS", "-u12"));
    CHECK(set_environment("GIT_FLUSH", "0"));
    const Session hostile = opened(repo.path());
    for (const std::string variable :
         {"LANGUAGE", "GIT_INDEX_FILE", "GIT_DIFF_OPTS", "GIT_FLUSH"}) {
      CHECK(remove_environment(variable));
    }
    CHECK(hostile.saved() == clean.saved());
    CHECK(shown(hostile.changes().files, hostile.saved().plan) ==
          shown(clean.changes().files, clean.saved().plan));
  }
}

TEST_CASE("two functions changed for different reasons open as two commits, the second time too") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  const std::string file = repo.path() + "/tools.py";
  write_file(file, "def load(path):\n    opened = path\n\ndef total(items):\n    amount = 1\n");
  commit_all(repo.path());
  write_file(file, "def load(path):\n    opened = 5\n\ndef total(items):\n    amount = 2\n");
  CHECK(shown_in(repo.path()) == Shown{"tools.py", "tools.py"});
  CHECK(shown_in(repo.path()) == Shown{"tools.py", "tools.py"});
}

TEST_CASE("nothing uncommitted gives a plan with no commits") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  const Session planned = opened(repo.path());
  CHECK(planned.changes().files.empty());
  CHECK(planned.saved().plan == Plan{});
}

TEST_CASE("git lfs files are binary assets that count their pointers' bytes") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  write_file(repo.path() + "/old.png", pointer('1'));
  write_file(repo.path() + "/out/notes.txt", pointer('3'));
  write_file(repo.path() + "/in/data.json", "{}\n");
  commit_all(repo.path());
  remove_file(repo.path() + "/old.png");
  write_file(repo.path() + "/.gitattributes", "*.svg filter=lfs\n");
  write_file(repo.path() + "/logo.png", pointer('2'));
  write_file(repo.path() + "/icon.svg", "<svg>raw</svg>\n");
  write_file(repo.path() + "/out/notes.txt", "one\ntwo\nthree\n");
  write_file(repo.path() + "/in/data.json", pointer('4'));
  const Session planned = opened(repo.path());
  CHECK(shown(planned.changes().files, planned.saved().plan) ==
        Shown{".gitattributes", "mechanical: icon.svg logo.png old.png", "mechanical: in/data.json",
              "out/notes.txt"});
  const Counts counts = count(planned.changes().files, planned.saved().plan);
  CHECK(counts.binary_files == 4);
  CHECK(counts.binary_bytes == 275);
  CHECK(counts.total == Count{.files = 6, .lines = 7});
}

TEST_CASE("a file moved out of git lfs is one piece with all its changed lines") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  write_file(repo.path() + "/logo.svg", pointer('1'));
  commit_all(repo.path());
  write_file(repo.path() + "/logo.svg", "<svg>\n <a/>\n <b/>\n</svg>\n");
  const Session planned = opened(repo.path());
  const std::vector<Slot> slots = slots_of(planned.changes().files);
  REQUIRE(slots.size() == 1);
  CHECK(id_of(planned.changes().files, slots, Piece{.slot = 0}) == "logo.svg:0");
  CHECK(slots[0].signs == "---++++");
}

TEST_CASE("a file renamed between text and binary is a binary asset, either way") {
  std::string lines;
  for (int line = 0; line < 20; ++line) {
    lines += "line " + std::to_string(line) + "\n";
  }
  const std::string binary = lines + std::string(1, '\0');
  const std::string text_name = "notes.txt";
  const std::string binary_name = "notes.bin";
  for (const auto& [from, to, old_text, new_text] :
       {std::array{text_name, binary_name, lines, binary},
        std::array{binary_name, text_name, binary, lines}}) {
    CAPTURE(from);
    const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
    write_file(repo.path() + "/" + from, old_text);
    commit_all(repo.path());
    move_file(repo.path() + "/" + from, repo.path() + "/" + to);
    write_file(repo.path() + "/" + to, new_text);
    set_user_diff_settings(repo.path());
    const Session planned = opened(repo.path());
    REQUIRE(planned.changes().files.size() == 1);
    CHECK(planned.changes().files[0].diff.old_path == from);
    CHECK(shown(planned.changes().files, planned.saved().plan) == Shown{"mechanical: " + to});
  }
}

TEST_CASE("a file renamed with no change is a binary asset when either path's attributes say so") {
  for (const auto& [from, to] : {std::array<std::string, 2>{"notes.txt", "notes.dat"},
                                 std::array<std::string, 2>{"notes.dat", "notes.txt"}}) {
    CAPTURE(from);
    const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
    write_file(repo.path() + "/.gitattributes", "*.dat binary\n");
    write_file(repo.path() + "/" + from, "one\ntwo\n");
    commit_all(repo.path());
    move_file(repo.path() + "/" + from, repo.path() + "/" + to);
    const Session planned = opened(repo.path());
    REQUIRE(planned.changes().files.size() == 1);
    CHECK(planned.changes().files[0].diff.old_path == from);
    CHECK(shown(planned.changes().files, planned.saved().plan) == Shown{"mechanical: " + to});
  }
}

TEST_CASE("renames pair as git's diff pairs them, up to a thousand files and past it") {
  for (const std::size_t count : {std::size_t{1000}, std::size_t{1001}}) {
    CAPTURE(count);
    std::string base = commit_header("base", "1700000000");
    std::string moved = commit_header("moved", "1700000100");
    const bool paired = count <= 1000;
    std::vector<std::string> want;
    for (std::size_t at = 0; at < count; ++at) {
      std::string text;
      for (std::size_t line = 0; line < 20; ++line) {
        text += "file " + std::to_string(at) + " line " + std::to_string(line) + "\n";
      }
      const std::string name = std::to_string(at);
      base += inline_file(name + ".bin", text + std::string(1, '\0'));
      moved += "D " + name + ".bin\n" + inline_file(name + ".txt", text);
      want.push_back(name + (paired ? ".txt" : ".bin"));
    }
    const Folder repo = fixture_from(base + "\n" + moved);
    set_user_diff_settings(repo.path());
    const Session planned = opened(repo.path());
    CHECK(planned.changes().files.size() == (paired ? count : 2 * count));
    std::vector<std::string> binary;
    for (const ChangedFile& file : planned.changes().files) {
      if (file.binary) {
        binary.push_back(file.diff.new_path);
      }
    }
    std::ranges::sort(binary);
    std::ranges::sort(want);
    CHECK(binary == want);
  }
}

TEST_CASE("a binary file named like code is not code and names nothing") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  write_file(repo.path() + "/util.py", "x = 1\n");
  write_file(repo.path() + "/app.py", "import util\n" + std::string(1, '\0'));
  const Session planned = opened(repo.path());
  REQUIRE(planned.changes().files.size() == 2);
  CHECK(planned.changes().files[0].diff.new_path == "app.py");
  CHECK(!planned.changes().files[0].code);
  CHECK(shown(planned.changes().files, planned.saved().plan) ==
        Shown{"mechanical: app.py", "util.py"});
}

TEST_CASE("a submodule is config, new, moved or deleted, even when it is named like code") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  {
    const Folder gone(repo.path() + "/gone.ts");
    for (const std::string name : {"gone.ts", "old.ts"}) {
      CHECK(run_git(repo.path(), {"init", "-q", name}).status == 0);
      CHECK(
          run_git(repo.path() + "/" + name, {"commit", "-q", "--allow-empty", "-m", name}).status ==
          0);
    }
    commit_all(repo.path());
  }
  move_file(repo.path() + "/old.ts", repo.path() + "/moved.ts");
  CHECK(run_git(repo.path(), {"init", "-q", "vendor.ts"}).status == 0);
  CHECK(run_git(repo.path() + "/vendor.ts", {"commit", "-q", "--allow-empty", "-m", "vendor"})
            .status == 0);
  write_file(repo.path() + "/z.ts", "export const z = 1;\n");
  set_user_diff_settings(repo.path());
  CHECK(shown_in(repo.path()) == Shown{"vendor.ts", "z.ts", "gone.ts", "moved.ts"});
}

TEST_CASE("a deleted file goes after the files that named it, from where they were") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  const std::string shared =
      "export const one = 1;\nexport const two = 2;\nexport const three = 3;\n";
  write_file(repo.path() + "/src/lib/gone.ts", "export default 1;\n");
  write_file(repo.path() + "/src/lib/user.ts", "import gone from \"./gone\";\n" + shared);
  commit_all(repo.path());
  remove_file(repo.path() + "/src/lib/gone.ts");
  move_file(repo.path() + "/src/lib/user.ts", repo.path() + "/src/user.ts");
  write_file(repo.path() + "/src/user.ts", shared);
  CHECK(shown_in(repo.path()) == Shown{"src/user.ts", "src/lib/gone.ts"});
}

TEST_CASE("the paths in a moved file are read from where it moved to") {
  const Folder repo = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  const std::string one = "export const one = 1;\nexport const four = 4;\nexport const five = 5;\n";
  write_file(repo.path() + "/old/app.ts", one);
  commit_all(repo.path());
  write_file(repo.path() + "/new/util.ts",
             "import { one } from \"./app\";\nexport const two = 2;\n");
  move_file(repo.path() + "/old/app.ts", repo.path() + "/new/app.ts");
  write_file(repo.path() + "/new/app.ts", "import { two } from \"./util\";\n" + one);
  CHECK(shown_in(repo.path()) == Shown{"new/app.ts new/util.ts"});
}

TEST_CASE("diff text that can't be read, or a path that isn't UTF-8, is refused") {
  const Folder folder = real_tip("cobra", "db3ddb5cf4..c8289c1030");
  const Repo repo = find_repo(git_in(folder.path())).value_or(Repo{});
  const std::string base = "4b825dc642cb6eb9a060e54bf8d69288fbee4904";
  CHECK(usage_error(changes_in(
            repo, Uncommitted{.base = base, .tree = base, .diff = "not a diff\n", .branch = "main"},
            {})) == "cannot read git's diff output");
  const std::string diff =
      "diff --git a/caf\xFF"
      "e.txt b/caf\xFF"
      "e.txt\n"
      "new file mode 100644\n"
      "index 0000000000000000000000000000000000000000..e69de29bb2d1d6434b8b29ae775ad8c2e48c5391\n";
  CHECK(usage_error(changes_in(
            repo, Uncommitted{.base = base, .tree = base, .diff = diff, .branch = "main"}, {})) ==
        "path is not UTF-8: caf\\xFFe.txt");
  const std::string bad = std::string("caf") + '\xFF' + "e.txt";
  const std::string good = "cafe.txt";
  for (const auto& [from, to] : {std::pair{bad, good}, std::pair{good, bad}}) {
    const std::string renamed = "diff --git a/" + from + " b/" + to +
                                "\nsimilarity index 100%\nrename from " + from + "\nrename to " +
                                to + "\n";
    CHECK(usage_error(changes_in(
              repo, Uncommitted{.base = base, .tree = base, .diff = renamed, .branch = "main"},
              {})) == "path is not UTF-8: caf\\xFFe.txt");
  }
}

TEST_CASE("a file's text is the planned one, and the old one for a deleted file") {
  const Folder folder = real_change("flask", "65b0eef303..b17bb9ed56");
  const std::string config = folder.path() + "/docs/config.rst";
  const std::string planned = file_text(config);
  const std::vector<ChangedFile> files = opened(folder.path()).changes().files;
  const Result<Repo> repo = find_repo(git_in(folder.path()));
  REQUIRE(repo);
  const auto text_of = [&](const std::string& path) {
    const auto found = std::ranges::find(
        files, path, [](const ChangedFile& file) -> const auto& { return file.diff.old_path; });
    REQUIRE(found != files.end());
    return file_text(*repo, found->diff).value_or("(failed)");
  };
  write_file(config, "changed since\n");
  CHECK(text_of("docs/config.rst") == planned);
  CHECK(text_of("docs/becomingbig.rst") ==
        run_git(folder.path(), {"show", "HEAD:docs/becomingbig.rst"}).out);
}

TEST_CASE("the log is the newest 300 commits with merges, whatever the settings, or nothing yet") {
  const Folder folder = real_change("flask", "65b0eef303..b17bb9ed56");
  for (const auto& [name, value] :
       {std::pair{"i18n.logOutputEncoding", "UTF-16"}, std::pair{"core.abbrev", "12"},
        std::pair{"log.showSignature", "true"}}) {
    CHECK(run_git(folder.path(), {"config", name, value}).status == 0);
  }
  const auto log_in = [](const std::string& path) {
    return find_repo(git_in(path)).and_then(recent_log).value_or("(failed)");
  };
  const std::string log = log_in(folder.path());
  CHECK(std::ranges::count(log, '\n') == 300);
  CHECK(log.starts_with("65b0eef3 Merge pull request #4500 from pallets/release-2.1.0\n"));
  const Folder empty = temp_folder();
  CHECK(run_git(empty.path(), {"init", "-q"}).status == 0);
  CHECK(log_in(empty.path()).empty());
}
}
