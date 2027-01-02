#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "app/session.hpp"
#include "fixture.hpp"
#include "session/sessions.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
TEST_CASE("a change in a repository comes out as rows on the screen") {
  const Folder repo = temp_folder();
  CHECK(run_git(repo.path(), {"init", "-q"}).status == 0);
  write_file(repo.path() + "/cart.js", "export const total = 1\n");
  write_file(repo.path() + "/cart.test.js", "test('total')\n");
  const Session session = opened(repo.path());
  const Changeset& changes = session.changes();
  const std::vector<std::string> shown =
      left_side(opened(changes.files, changes.links, session.saved().plan, changes.style));
  CHECK(shown[2] == boxed("1 planned · 0 reviewed · no problems"));
  CHECK(shown[18] == boxed("#1   add cart", "2"));
}
}
