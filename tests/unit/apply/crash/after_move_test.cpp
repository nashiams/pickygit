#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "apply/prepared.hpp"
#include "fixture.hpp"
#include "git/change/change_in.hpp"
#include "git/write/written.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
struct Trouble {
  bool everywhere{};
  std::string command{};
  std::string undo{};
  std::string reason{};
};
}

TEST_CASE("whatever goes wrong after the branch moved, the apply says that the commits are there") {
  const std::vector<Trouble> troubles{
      {false, "kill -9 $PPID", "true", ""},
      {false, "chmod a-w .git/pickygit", "chmod u+w .git/pickygit", "cannot write .git/pickygit/"},
      {false, "chmod a-w .git/pickygit/ops.jsonl", "chmod u+w .git/pickygit/ops.jsonl",
       "cannot write .git/pickygit/ops.jsonl: "},
      {false, "echo x > locked.txt; chmod a-r locked.txt", "rm -f locked.txt", "git add failed: "},
      {true, "rm .git/pickygit/plan.json; mkdir -p .git/pickygit/plan.json/x",
       "rm -r .git/pickygit/plan.json", "cannot write .git/pickygit/plan.json: "},
      {true, "git rev-parse HEAD > .git/MERGE_HEAD", "rm .git/MERGE_HEAD",
       "a merge is in progress"}};
  for (const Trouble& trouble : troubles) {
    if (!trouble.everywhere && !posix()) {
      continue;
    }
    CAPTURE(trouble.command);
    const Folder repo = own_change();
    const std::string tree = change_in(repo.path()).tree;
    Session session = opened(repo.path());
    const Preparation preparation = prepared(session);
    hooked(repo.path(), "reference-transaction",
           "[ \"$1\" = committed ] || exit 0\n" + trouble.command + "\n");
    const std::string told = message_of(apply(session, preparation));
    CHECK(told.starts_with(trouble.reason.empty()
                               ? "(no error)"
                               : "the commits are written; start pickygit again to finish: " +
                                     trouble.reason));
    CHECK(said(repo.path(), {"rev-parse", "HEAD^{tree}"}) == tree);
    said(repo.path(), {"-c", "alias.undo=!" + trouble.undo, "undo"});
    CHECK(opened(repo.path()).changes().files.empty());
    CHECK(status_of(repo.path()).empty());
  }
}
}
