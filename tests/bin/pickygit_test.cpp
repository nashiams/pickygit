#include <doctest/doctest.h>

#include <array>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "corpus.hpp"
#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
namespace {
const std::string usage = "usage: pickygit [apply | --version]\n";
const std::string version = "pickygit 0.3.0\n";
const std::string cannot_write = "pickygit: cannot write to stdout\n";
const std::string assert_expr = "args.size() < 2 || std::string_view(\"\\\"\\\\\").empty()";

struct Bug {
  std::string test_case;
  std::string file;
};
}

TEST_CASE("--version prints the version and nothing else") {
  CHECK(run_program({programs().pickygit, "--version"}) == Ran{0, version, ""});
}

TEST_CASE("--version needs no repo and no git, and plans nothing in a repo") {
  const std::vector<std::string> call{programs().pickygit, "--version"};
  const Folder outside = temp_folder();
  CHECK(run_program(call, outside.path()) == Ran{0, version, ""});
  {
    const Variables path({{"PATH", joined(path_without_git())}});
    CHECK(run_program(call, outside.path()) == Ran{0, version, ""});
  }
  const Folder repo = real_change("cobra", "db3ddb5cf4..c8289c1030");
  CHECK(run_program(call, repo.path()) == Ran{0, version, ""});
  CHECK(!path_exists(repo.path() + "/.git/pickygit"));
}

TEST_CASE("any arguments but --version or apply alone print the usage") {
  const std::vector<std::vector<std::string>> calls{{"--help"},
                                                    {"version"},
                                                    {"--version", "extra"},
                                                    {"extra", "--version"},
                                                    {"--version", "--version"},
                                                    {"apply", "--version"},
                                                    {"apply", "apply"},
                                                    {"apply="},
                                                    {"--version="},
                                                    {"--version=true"},
                                                    {"/version"},
                                                    {"--"},
                                                    {"--", "--version"},
                                                    {"--version", "--"},
                                                    {"-"},
                                                    {"--="}};
  for (const std::vector<std::string>& args : calls) {
    std::vector<std::string> command{programs().pickygit};
    command.insert(command.end(), args.begin(), args.end());
    CAPTURE(command);
    CHECK(run_program(command) == Ran{2, "", usage});
  }
}

TEST_CASE("a missing standard handle on windows is a closed stream" * doctest::skip(posix())) {
  const auto call = [](const std::string& missing) {
    return run_program({programs().missing_handle, missing, programs().pickygit, "--version"});
  };
  CHECK(call("in") == Ran{0, version, ""});
  CHECK(call("out") == Ran{1, "", cannot_write});
  CHECK(call("err") == Ran{0, version, ""});
}

TEST_CASE("a passing assert lets the program go on") {
  CHECK(run_program({programs().assert_probe}) == Ran{0, "continued\n", ""});
}

TEST_CASE("a failed assert prints one json line and exits 4") {
  const std::string line = bug_line(assert_expr, "assert_probe.cpp", 17);
  CHECK(cut_file(run_program({programs().assert_probe, "one"}), "assert_probe.cpp") ==
        Ran{4, "", line});
  CHECK(cut_file(run_program({programs().assert_probe, "one", "two"}), "assert_probe.cpp") ==
        Ran{4, "kept\n", line});
}

TEST_CASE("a unit case that breaks an assert is a bug line from the assert's file") {
  std::vector<Bug> bugs{
      {"an empty argument to git is a bug", "src/git/git.cpp"},
      {"a build folder without an absolute cache path is a bug", "src/git/write/build_folder.cpp"},
      {"a row whose query tree-sitter refuses is a bug", "src/lang/query.cpp"},
      {"a row whose query captures a name the reader does not know is a bug", "src/lang/query.cpp"},
      {"a row whose query uses a predicate the reader does not know is a bug",
       "src/lang/query.cpp"}};
  if (posix()) {
    bugs.push_back(
        {"a build folder without an id of its own is a bug", "src/git/write/build_folder.cpp"});
  }
  for (const Bug& bug : bugs) {
    CAPTURE(bug.test_case);
    const Ran ran = cut_file(
        run_program({programs().unit, "--no-intro", "--no-skip", "--test-case=" + bug.test_case}),
        bug.file);
    const nlohmann::ordered_json line = nlohmann::ordered_json::parse(ran.err, nullptr, false);
    REQUIRE(line.is_object());
    const std::string expr = line.value("expr", std::string{});
    const int at = line.value("line", 0);
    CHECK(!expr.empty());
    CHECK(at > 0);
    CHECK(ran == Ran{4, "", bug_line(expr, bug.file, at)});
  }
}

TEST_CASE("a bug line escapes the bytes of its text that are not utf-8") {
  const std::array<std::array<std::string, 2>, 6> rows{{
      {"a\xFF\x62", "a\\xFFb"},
      {"\x80", "\\x80"},
      {"\xE2\x82", "\\xE2\\x82"},
      {"\xC0\xAF", "\\xC0\\xAF"},
      {"\xED\xA0\x80", "\\xED\\xA0\\x80"},
      {"caf\xC3\xA9", "caf\xC3\xA9"},
  }};
  const std::string out("out\0\r\n", 6);
  for (const auto& [expr, shown] : rows) {
    CAPTURE(hex(expr));
    CHECK(cut_file(run_program(bug_probe_command(out, expr)), "bug_probe.cpp") ==
          Ran{4, out, bug_line(shown, "bug_probe.cpp", 32)});
  }
}

TEST_CASE("a stream on /dev/full is reported, where /dev/full exists" *
          doctest::skip(!path_exists("/dev/full"))) {
  CHECK(run_program({programs().pickygit, "--version"}, ".", {}, Full::out) ==
        Ran{1, "", cannot_write});
  CHECK(run_program({programs().assert_probe, "one", "two"}, ".", {}, Full::err) ==
        Ran{4, "kept\n", ""});
}

TEST_CASE("a stdout pipe whose reader has closed is reported, on posix" * doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  CHECK(run_program({"mkfifo", "closed.fifo"}, folder.path()) == Ran{0, "", ""});
  const std::string closed_reader =
      "exec 3<>closed.fifo 4>closed.fifo 3<&-\nexec \"$0\" \"$@\" >&4 4>&-";
  CHECK(run_program({"sh", "-c", closed_reader, programs().pickygit, "--version"}, folder.path()) ==
        Ran{1, "", cannot_write});
}
}
