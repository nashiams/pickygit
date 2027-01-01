#include <doctest/doctest.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "core/diff/diff.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "prepared.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
struct Staged {
  std::string path{};
  std::function<void(const std::string&)> change{};
};

void ignored(const std::string& folder, const std::string& path) {
  write_file(folder + "/.git/info/exclude", path + "\n");
}

Session without(const std::string& folder, const std::string& path) {
  Session session = opened(folder);
  const std::vector<ChangedFile>& files = session.changes().files;
  const std::vector<Slot> slots = slots_of(files);
  std::vector<Piece> pieces{};
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    const FileDiff& diff = files[slots[slot].file].diff;
    if (diff.old_path == path || diff.new_path == path) {
      pieces.push_back(Piece{.slot = slot});
    }
  }
  REQUIRE(!pieces.empty());
  took(session, Edit{Move{.pieces = pieces, .to = left_out}});
  return session;
}
}

TEST_CASE("a file that is left out stays staged exactly as it was") {
  const std::vector<Staged> table{{"secret.env",
                                   [](const std::string& folder) {
                                     ignored(folder, "secret.env");
                                     said(folder, {"rm", "-q", "--cached", "secret.env"});
                                   }},
                                  {"made.txt",
                                   [](const std::string& folder) {
                                     ignored(folder, "made.txt");
                                     write_file(folder + "/made.txt", "made\n");
                                     said(folder, {"add", "-f", "made.txt"});
                                   }},
                                  {"run.sh",
                                   [](const std::string& folder) {
                                     said(folder, {"config", "core.fileMode", "false"});
                                     said(folder, {"update-index", "--chmod=+x", "run.sh"});
                                   }},
                                  {"kept.txt",
                                   [](const std::string& folder) {
                                     write_file(folder + "/kept.txt", "staged\n");
                                     said(folder, {"add", "kept.txt"});
                                     write_file(folder + "/kept.txt", "on disk\n");
                                   }},
                                  {"place/left.txt", [](const std::string& folder) {
                                     remove_file(folder + "/place");
                                     write_file(folder + "/place/in.txt", "in\n");
                                     write_file(folder + "/place/left.txt", "staged\n");
                                     said(folder, {"add", "-A", "place"});
                                     write_file(folder + "/place/left.txt", "on disk\n");
                                   }}};
  for (const Staged& staged : table) {
    CAPTURE(staged.path);
    const Folder repo = empty_repo();
    for (const std::string name : {"a.txt", "kept.txt", "place", "run.sh", "secret.env"}) {
      write_file(repo.path() + "/" + name, name + "\n");
    }
    committed(repo.path(), "base");
    write_file(repo.path() + "/a.txt", "more\n");
    write_file(repo.path() + "/b.txt", "new\n");
    staged.change(repo.path());
    const std::string entry = said(repo.path(), {"ls-files", "-s", staged.path});
    Session session = without(repo.path(), staged.path);
    applied(session);
    CHECK(said(repo.path(), {"ls-files", "-s", staged.path}) == entry);
    CHECK(said(repo.path(), {"diff", "--cached", "--name-only"}) == staged.path);
    CHECK(said(repo.path(), {"status", "--porcelain", "a.txt", "b.txt"}).empty());
    CHECK(session.changes().files.size() == 1);
    applied(session);
    CHECK(said(repo.path(), {"diff", "--cached", "--name-only"}).empty());
  }
}

TEST_CASE("files of any name are in step with the index after an apply") {
  const Folder repo = empty_repo();
  write_file(repo.path() + "/a.txt", "a\n");
  committed(repo.path(), "base");
  write_file(repo.path() + "/\xc3\xa4 b.txt", "b\n");
  if (posix()) {
    write_file(repo.path() + "/:100644 c.txt", "c\n");
    write_file(repo.path() + "/\"tab\t\".txt", "d\n");
  }
  Session session = opened(repo.path());
  applied(session);
  CHECK(status_of(repo.path()).empty());
}
}
