#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/git.hpp"

namespace pickygit {
TEST_CASE("a lent run reads its caller's input" * doctest::skip()) {
  const Folder folder = temp_folder();
  const Git git = git_in(folder.path());
  CHECK(git.run_lent({"hash-object", "--stdin"}).transform(one_line) ==
        one_line(run_git(folder.path(), {"hash-object", "--stdin"}, "typed\n").out));
  const std::vector<std::string> wrong{"-c", "a.b=c", "hash-object", "missing"};
  CHECK(usage_error(git.run_lent(wrong)) == usage_error(git.run(wrong)));
  const std::string last =
      usage_error(git.run_lent({"-c", "alias.look=!ls first second; exit 3", "look"}));
  CHECK(last.starts_with("git look failed: ls: "));
  CHECK(last.contains("second"));
  CHECK(!last.contains("first"));
  if (posix()) {
    const std::string two = "alias.two=!printf 'one\\nax\\r\\n\\n' >&2; exit 3";
    CHECK(usage_error(git.run_lent({"-c", two, "two"})) == "git two failed: ax");
  }
  CHECK(usage_error(git.run_lent({"-c", "alias.mute=!exit 3", "mute"})) ==
        "git mute failed: exit 3");
  const Git nowhere{git.program, folder.path() + "/missing"};
  CHECK(usage_error(nowhere.run_lent({"version"})) == usage_error(nowhere.run({"version"})));
}

TEST_CASE("a program that holds the terminal when git is gone is waited for" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Git git = git_in(folder.path());
  const std::string file = folder.path() + "/message";
  const std::string slow = folder.path() + "/slow";
  make_script(slow, "#!/bin/sh\nexec 2>&-\nkill -9 $PPID\nsleep 1\necho done >> '" + file + "'\n");
  const Variables editor({{"GIT_EDITOR", slow}});
  write_file(file, "");
  CHECK(usage_error(git.edit(file, 1)) == "the editor ended with exit 137");
  CHECK(file_text(file) == "done\n");
  write_file(file, "");
  CHECK(usage_error(git.run_lent({"-c", "alias.slow=!'" + slow + "' >&-; true", "slow"}))
            .starts_with("git slow failed: "));
  CHECK(file_text(file) == "done\n");
}
}
