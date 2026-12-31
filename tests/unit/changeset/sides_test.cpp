#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <vector>

#include "app/changeset.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"
#include "fixture.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
using Commands = std::vector<std::vector<std::string>>;

void run_all(const Folder& repo, const Commands& commands) {
  for (const std::vector<std::string>& args : commands) {
    REQUIRE(run_git(repo.path(), args).status == 0);
  }
}

std::string id_of(const Folder& repo, const std::vector<std::string>& args,
                  std::string_view text = {}) {
  const Ran ran = run_git(repo.path(), args, text);
  REQUIRE(ran.status == 0);
  return ran.out.substr(0, ran.out.size() - 1);
}

Folder uncommitted_sides() {
  Folder repo = temp_folder();
  write_file(repo.path() + "/build.sh", "make all\n");
  write_file(repo.path() + "/gone.txt", "nobody reads this\n");
  write_file(repo.path() + "/run.sh", "echo run\n");
  run_all(repo, {{"init", "-q"},
                 {"config", "core.fileMode", "false"},
                 {"add", "-A"},
                 {"update-index", "--chmod=+x", "run.sh"}});
  const std::string target = id_of(repo, {"hash-object", "-w", "--stdin"}, "run.sh");
  run_all(repo, {{"update-index", "--add", "--cacheinfo", "120000," + target + ",latest"},
                 {"commit", "-q", "-m", "base"},
                 {"checkout", "--", "latest"},
                 {"mv", "run.sh", "start.sh"},
                 {"mv", "latest", "newest"},
                 {"update-index", "--chmod=+x", "build.sh"}});
  remove_file(repo.path() + "/gone.txt");
  write_file(repo.path() + "/added.txt", "1\n2\n3\n");
  return repo;
}

std::string row(const FileDiff& file) {
  return file.old_path + " " + file.old_mode + " " + file.old_id + " > " + file.new_path + " " +
         file.new_mode + " " + file.new_id;
}
}

TEST_CASE("each file has git's mode and id on each side it has, though its diff names none") {
  const Folder repo = uncommitted_sides();
  const std::string added = id_of(repo, {"hash-object", "added.txt"});
  const std::string build = id_of(repo, {"rev-parse", "HEAD:build.sh"});
  const std::string gone = id_of(repo, {"rev-parse", "HEAD:gone.txt"});
  const std::string latest = id_of(repo, {"rev-parse", "HEAD:latest"});
  const std::string run = id_of(repo, {"rev-parse", "HEAD:run.sh"});
  const Session session = opened(repo.path());
  std::vector<std::string> rows;
  for (const ChangedFile& file : session.changes().files) {
    rows.push_back(row(file.diff));
  }
  CHECK(rows == std::vector<std::string>{
                    "added.txt   > added.txt 100644 " + added,
                    "build.sh 100644 " + build + " > build.sh 100755 " + build,
                    "gone.txt 100644 " + gone + " > gone.txt  ",
                    "latest 120000 " + latest + " > newest 120000 " + latest,
                    "run.sh 100755 " + run + " > start.sh 100755 " + run,
                });
}

TEST_CASE("the text of a file that was only renamed, or only changed its mode, is read") {
  const Folder repo = uncommitted_sides();
  const Session session = opened(repo.path());
  std::vector<std::string> texts;
  for (const ChangedFile& file : session.changes().files) {
    texts.push_back(file_text(session.repo(), file.diff).value_or("(not read)"));
  }
  CHECK(texts == std::vector<std::string>{"1\n2\n3\n", "make all\n", "nobody reads this\n",
                                          "run.sh", "echo run\n"});
}
}
