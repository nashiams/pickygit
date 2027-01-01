#include <doctest/doctest.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <string>

#include "check/check.hpp"
#include "core/base.hpp"
#include "fixture.hpp"
#include "shell.hpp"

namespace pickygit {
namespace {
const std::string holds_a_lock =
    "perl -e 'setpgrp; open F, q(>held); flock F, 2; $n = 4e8; $big = q(x) x $n; $| = 1; "
    "print qq($$\\n); sleep 120' > child & ";

bool locked(const std::string& folder) {
  const int held = open((folder + "/held").c_str(), O_RDONLY);
  CHECK(held >= 0);
  const bool taken = flock(held, LOCK_EX | LOCK_NB) != 0;
  static_cast<void>(close(held));
  return taken;
}
}

TEST_CASE("nothing of a program works on once it is dropped") {
  const Folder folder = temp_folder();
  {
    const Result<Program> program = start(shell(folder.path(), holds_a_lock + "wait"));
    REQUIRE(program);
    static_cast<void>(left_behind(folder.path()));
    CHECK(locked(folder.path()));
  }
  CHECK_FALSE(locked(folder.path()));
}

TEST_CASE("a program that kills its whole group has failed, and a drop still ends the rest") {
  const Folder folder = temp_folder();
  {
    const Result<Program> program = start(
        shell(folder.path(), holds_a_lock + "until [ -e go ]; do sleep 0.05; done; kill -9 0"));
    REQUIRE(program);
    static_cast<void>(left_behind(folder.path()));
    write_file(folder.path() + "/go", "");
    CHECK(program->wait(enough) == 137);
    CHECK(locked(folder.path()));
  }
  CHECK_FALSE(locked(folder.path()));
}

TEST_CASE("a process that has ended but that nobody collects does not hold up a drop") {
  const Folder folder = temp_folder();
  std::string keeper;
  auto began = std::chrono::steady_clock::now();
  {
    const Result<Program> program =
        start(shell(folder.path(),
                    "perl -MPOSIX -e 'if (!fork) { sleep 120; exit } POSIX::setsid(); $| = 1; "
                    "print qq($$\\n); sleep 60' > child & wait"));
    REQUIRE(program);
    keeper = left_behind(folder.path());
    began = std::chrono::steady_clock::now();
  }
  CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(4));
  CHECK(kill(std::stoi(keeper), SIGKILL) == 0);
}
}
