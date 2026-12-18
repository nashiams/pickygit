#pragma once
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "fixture.hpp"

namespace pickygit {
struct Run {
  std::string name{};
  std::string fixture{};
  std::vector<std::vector<std::string>> git{};
  std::string folder{"."};
};

inline std::vector<Run> runs() {
  std::vector<Run> table{
      {.name = "typescript", .fixture = "lang/typescript"},
      {.name = "cpp", .fixture = "lang/cpp"},
      {.name = "rust", .fixture = "lang/rust"},
      {.name = "python", .fixture = "lang/python"},
      {.name = "go", .fixture = "lang/go"},
      {.name = "mixed", .fixture = "rules/mixed"},
      {.name = "clean", .fixture = "states/clean"},
      {.name = "unborn", .fixture = "states/unborn"},
      {.name = "detached", .fixture = "states/basic", .git = {{"checkout", "-q", "--detach"}}},
      {.name = "subfolder", .fixture = "states/basic", .folder = "sub"},
      {.name = "worktree",
       .fixture = "states/basic",
       .git = {{"worktree", "add", "-q", "-b", "linked", "linked", "ORIG_HEAD"},
               {"-C", "linked", "reset", "-q", "HEAD~1"}},
       .folder = "linked"},
      {.name = "utf8",
       .fixture = "states/basic",
       .git = {{"checkout", "-q", "-b", "caf\xC3\xA9"}}}};
  if (holds_non_utf8_names()) {
    table.push_back({.name = "branch",
                     .fixture = "states/basic",
                     .git = {{"checkout", "-q", "-b", std::string("caf\xFF") + "e"}}});
  }
  return table;
}

inline Folder prepared(const Run& run) {
  Folder repo = fixture(run.fixture);
  for (const std::vector<std::string>& args : run.git) {
    CHECK(run_git(repo.path(), args).status == 0);
  }
  return repo;
}
}
