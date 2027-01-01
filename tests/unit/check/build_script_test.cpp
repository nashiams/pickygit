#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "check/check.hpp"
#include "core/base.hpp"
#include "fixture.hpp"
#include "shell.hpp"

namespace pickygit {
TEST_CASE("a build ends with the exit code of its command") {
  const Folder folder = temp_folder();
  const std::vector<std::pair<std::string, int>> cases{{"true", 0},
                                                       {"false", 1},
                                                       {"exit 3 # note", 3},
                                                       {"false\ntrue", 0},
                                                       {"true &&\nfalse", 1},
                                                       {"kill $$; false", 1},
                                                       {"trap 'kill 0' EXIT; exit 1", 143},
                                                       {"exec sh -c 'kill -SEGV $$'", 139}};
  for (const std::pair<std::string, int>& wanted : cases) {
    CAPTURE(wanted.first);
    CHECK(code_of(shell(folder.path(), build_script(wanted.first))) == wanted.second);
  }
}

TEST_CASE("a build sees none of the variables git sets for its own repo") {
  const Folder folder = temp_folder();
  CHECK(run_git(folder.path(), {"init", "-q"}).status == 0);
  const std::string text = "echo \"[$GIT_DIR$GIT_INDEX_FILE$GIT_CONFIG_PARAMETERS]\"";
  Command command = shell(folder.path(), build_script(text));
  command.env = {"GIT_DIR=" + folder.path() + "/.git", "GIT_INDEX_FILE=other"};
  CHECK(code_of(command) == 0);
  CHECK(file_text(command.log) == "[]\n");
}
}
