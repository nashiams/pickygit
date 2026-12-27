#pragma once
#include <doctest/doctest.h>

#include <functional>
#include <string>
#include <vector>

#include "corpus.hpp"
#include "fixture.hpp"

namespace pickygit {
struct Run {
  std::string name{};
  std::function<Folder()> repo{};
  std::vector<std::vector<std::string>> git{};
  std::string folder{"."};
};

inline Folder cobra_change() { return real_change("cobra", "db3ddb5cf4..c8289c1030"); }

inline std::vector<Run> runs() {
  std::vector<Run> table{
      {.name = "mixed", .repo = [] { return fixture("rules/mixed"); }},
      {.name = "clean", .repo = [] { return real_tip("cobra", "db3ddb5cf4..c8289c1030"); }},
      {.name = "unborn", .repo = [] { return fixture("states/unborn"); }},
      {.name = "detached", .repo = cobra_change},
      {.name = "subfolder", .repo = cobra_change, .folder = "doc"},
      {.name = "worktree",
       .repo = cobra_change,
       .git = {{"worktree", "add", "-q", "-b", "linked", "linked", "ORIG_HEAD"},
               {"-C", "linked", "reset", "-q", "HEAD~3"}},
       .folder = "linked"},
      {.name = "utf8", .repo = cobra_change, .git = {{"checkout", "-q", "-b", "caf\xC3\xA9"}}}};
  if (holds_non_utf8_names()) {
    table.push_back({.name = "branch",
                     .repo = cobra_change,
                     .git = {{"checkout", "-q", "-b", std::string("caf\xFF") + "e"}}});
  }
  return table;
}

inline Folder prepared(const Run& run) {
  Folder repo = run.repo();
  for (const std::vector<std::string>& args : run.git) {
    CHECK(run_git(repo.path(), args).status == 0);
  }
  return repo;
}
}
