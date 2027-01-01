#include <doctest/doctest.h>

#include <cstdio>
#include <string>

#include "check/check.hpp"
#include "core/base.hpp"
#include "fixture.hpp"
#include "shell.hpp"

namespace pickygit {
TEST_CASE("a large exit code is never a success") {
  const Folder folder = temp_folder();
  Command command = shell(folder.path(), "");
  for (const int code : {256, 512, -1, -1073741819}) {
    command.args = {"cmd", "/c", "exit", std::to_string(code)};
    CHECK(code_of(command) == code);
  }
}

TEST_CASE("a build whose program crashes fails, also behind exec") {
  const Folder folder = temp_folder();
  const std::string crash = "cmd //c 'exit -1073741819'";
  CHECK(code_of(shell(folder.path(), build_script(crash))) == 139);
  CHECK(code_of(shell(folder.path(), build_script("exec " + crash))) == 139);
}

TEST_CASE("the files of a dropped program are free at once") {
  const Folder folder = temp_folder();
  const std::string big = "$n = 2e8; $big = q(x) x $n; $| = 1; print qq(up\\n); sleep 120";
  const Command command = shell(folder.path(), "perl -e '" + big + "' & wait");
  {
    const Result<Program> program = start(command);
    REQUIRE(program);
    CHECK(soon([&command] { return file_text(command.log) == "up\n"; }));
    CHECK(std::remove(command.log.c_str()) != 0);
  }
  CHECK(std::remove(command.log.c_str()) == 0);
}
}
