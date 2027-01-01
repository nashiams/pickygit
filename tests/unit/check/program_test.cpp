#include <doctest/doctest.h>

#include <chrono>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "check/check.hpp"
#include "core/base.hpp"
#include "fixture.hpp"
#include "shell.hpp"

namespace pickygit {
namespace {
bool gone(const std::string& folder, const std::string& child) {
  const std::string alive = "alias.alive=!kill -0 " + child;
  return soon([&] { return run_git(folder, {"-c", alive, "alive"}).status != 0; });
}
}

TEST_CASE("both streams of a program land in its log, which starts empty") {
  const Folder folder = temp_folder();
  const Command command = shell(folder.path(), "echo out; echo err >&2; echo out again; exit 3");
  write_file(command.log, std::string(1000, 'x'));
  CHECK(code_of(command) == 3);
  CHECK(file_text(command.log) == "out\nerr\nout again\n");
}

TEST_CASE("a program reads an empty stdin") {
  const Folder folder = temp_folder();
  const Command command = shell(folder.path(), "cat; echo \"cat ended with $?\"");
  CHECK(code_of(command) == 0);
  CHECK(file_text(command.log) == "cat ended with 0\n");
}

TEST_CASE("a program sees the caller's environment with the changes") {
  const Folder folder = temp_folder();
  const Variables variables(
      {{"PICKYGIT_KEPT", "kept"}, {"PICKYGIT_CHANGED", "old"}, {"PICKYGIT_REMOVED", "old"}});
  Command command =
      shell(folder.path(),
            "echo $PICKYGIT_KEPT $PICKYGIT_CHANGED ${PICKYGIT_REMOVED-removed} $PICKYGIT_ADDED");
  command.env = {"PICKYGIT_CHANGED=new", "PICKYGIT_REMOVED", "PICKYGIT_ADDED=added"};
  CHECK(code_of(command) == 0);
  CHECK(file_text(command.log) == "kept new removed added\n");
}

TEST_CASE("a program runs in a folder with spaces and letters outside ASCII") {
  const Folder folder = temp_folder();
  const std::string inner = folder.path() + "/two words é 木";
  write_file(inner + "/here", "found\n");
  const Command command = shell(inner, "cat here");
  CHECK(code_of(command) == 0);
  CHECK(file_text(command.log) == "found\n");
}

TEST_CASE("a program may print more than a pipe holds before anyone looks") {
  const Folder folder = temp_folder();
  const Command command = shell(folder.path(), "head -c 1000000 /dev/zero | tr '\\0' x");
  CHECK(code_of(command) == 0);
  CHECK((file_text(command.log) == std::string(1000000, 'x')));
}

TEST_CASE("waiting gives nothing while the program runs, then its exit code every time") {
  const Folder folder = temp_folder();
  const Command command =
      shell(folder.path(), "echo working; until [ -e go ]; do sleep 0.05; done; exit 5");
  const Result<Program> program = start(command);
  REQUIRE(program);
  CHECK(soon([&] { return file_text(command.log) == "working\n"; }));
  CHECK(program->wait(std::chrono::milliseconds(0)) == std::nullopt);
  CHECK(program->wait(std::chrono::milliseconds(20)) == std::nullopt);
  write_file(folder.path() + "/go", "");
  CHECK(program->wait(enough) == 5);
  CHECK(program->wait(enough) == 5);
}

TEST_CASE("a program has ended although its child still holds the log") {
  const Folder folder = temp_folder();
  std::string child;
  {
    const Result<Program> program = start(shell(folder.path(), leaves_a_child + "exit 4"));
    REQUIRE(program);
    CHECK(program->wait(enough) == 4);
    child = left_behind(folder.path());
  }
  CHECK(gone(folder.path(), child));
}

TEST_CASE("dropping a running program ends it and its children") {
  const Folder folder = temp_folder();
  std::string child;
  {
    const Result<Program> program = start(shell(folder.path(), leaves_a_child + "wait"));
    REQUIRE(program);
    child = left_behind(folder.path());
  }
  CHECK(gone(folder.path(), child));
}

TEST_CASE("only start makes a program, and it has one owner") {
  CHECK_FALSE(std::is_default_constructible_v<Program>);
  CHECK_FALSE(std::is_constructible_v<Program, std::shared_ptr<Running>>);
  CHECK_FALSE(std::is_copy_constructible_v<Program>);
  CHECK_FALSE(std::is_copy_assignable_v<Program>);
  const Folder folder = temp_folder();
  Result<Program> program = start(shell(folder.path(), "until [ -e go ]; do sleep 0.05; done"));
  REQUIRE(program);
  std::optional<Program> owner(std::move(*program));
  program = std::unexpected(Error{});
  CHECK(owner->wait(std::chrono::milliseconds(20)) == std::nullopt);
  write_file(folder.path() + "/go", "");
  CHECK(owner->wait(enough) == 0);
}

TEST_CASE("dropping one program leaves another one running") {
  const Folder first = temp_folder();
  const Folder second = temp_folder();
  Result<Program> dropped = start(shell(first.path(), leaves_a_child + "wait"));
  const Result<Program> other = start(shell(second.path(), leaves_a_child + "wait"));
  REQUIRE(dropped);
  REQUIRE(other);
  const std::string child = left_behind(first.path());
  static_cast<void>(left_behind(second.path()));
  const auto began = std::chrono::steady_clock::now();
  dropped = std::unexpected(Error{});
  CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(4));
  CHECK(gone(first.path(), child));
  CHECK(other->wait(std::chrono::milliseconds(0)) == std::nullopt);
}

TEST_CASE("a crash is not a success") {
  const Folder folder = temp_folder();
  Command command = shell(folder.path(), "");
  command.args = posix() ? std::vector<std::string>{"sh", "-c", "kill -SEGV $$"}
                         : std::vector<std::string>{"cmd", "/c", "exit", "-1073741819"};
  CHECK(code_of(command) == (posix() ? 139 : -1073741819));
  if (posix()) {
    command.args = {"sh", "-c", "kill -KILL 0"};
    for ([[maybe_unused]] const int run : std::views::iota(0, 20)) {
      CHECK(code_of(command) == 137);
    }
  }
}

TEST_CASE("what cannot start says so") {
  const Folder folder = temp_folder();
  Command command = shell(folder.path(), "");
  command.args = {"pickygit-no-such-program", "x"};
  CHECK(usage_error(start(command)) ==
        "cannot start pickygit-no-such-program in " + folder.path() + ": " +
            (posix() ? "No such file or directory" : "The system cannot find the file specified."));
  command = shell(folder.path(), "");
  command.folder = folder.path() + "/missing";
  CHECK(usage_error(start(command)) ==
        "cannot start git in " + command.folder + ": " +
            (posix() ? "No such file or directory" : "The directory name is invalid."));
  command = shell(folder.path(), "");
  command.log += "/below/a/file";
  CHECK(usage_error(start(command)) ==
        "cannot write " + command.log + ": " +
            (posix() ? "Not a directory" : "no such file or directory"));
}
}
