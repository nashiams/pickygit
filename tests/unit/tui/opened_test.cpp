#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
#include "edits.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
constexpr std::size_t plan_panel = 2;

State after(const std::vector<Change>& changes, const Plan& planned,
            const std::vector<Edit>& edits = {}) {
  const std::vector<ChangedFile> files = files_of(changes);
  return opened(files, links_of(changes), replayed(slots_of(files), planned, edits), Style{});
}

State reviewed(const std::vector<Change>& files, const std::vector<std::uint32_t>& commits) {
  std::vector<Edit> edits{};
  for (const std::uint32_t commit : commits) {
    edits.emplace_back(MarkReviewed{.commit = commit, .reviewed = true});
  }
  return after(files, placed({0, 1, 2, 3, 1}), edits);
}

FileRow folder(const std::string& name, std::size_t depth) {
  return {.name = name, .depth = depth, .folder = true};
}

FileRow file(const std::string& name, std::size_t depth, std::vector<std::uint32_t> commits,
             std::uint32_t at) {
  return {.name = name, .depth = depth, .change = 'M', .commits = std::move(commits), .file = at};
}
}

TEST_CASE("the cursor opens on the first unreviewed commit that changes existing lines") {
  const std::vector<Change> files{
      Change("a.ts").old_mode("").hunk(0, 1, {"+a"}), Change("b.ts").hunk(1, 1, {"-a", "+b"}),
      Change("c.ts").old_mode("").hunk(0, 1, {"+c"}), Change("d.ts").hunk(1, 1, {"-d", "+e"}),
      Change("e.ts").hunk(1, 1, {"-e", "+f"})};
  const State fresh = reviewed(files, {});
  CHECK(fresh.at[plan_panel] == 1);
  CHECK(fresh.open == 1);
  CHECK(fresh.reviewed == 0);
  CHECK(fresh.changing == 2);
  const State one = reviewed(files, {1});
  CHECK(one.at[plan_panel] == 3);
  CHECK(one.open == 3);
  CHECK(one.reviewed == 1);
  CHECK(one.changing == 1);
  const State both = reviewed(files, {1, 3});
  CHECK(both.at[plan_panel] == 0);
  CHECK(both.changing == 0);
  const State three = reviewed(files, {0, 1, 3});
  CHECK(three.at[plan_panel] == 2);
  CHECK(three.open == 2);
  const State all = reviewed(files, {0, 1, 2, 3});
  CHECK(all.at[plan_panel] == 0);
  CHECK(all.open == 0);
  CHECK(all.reviewed == 4);
}

TEST_CASE("a commit that needs a later one says which and the key that fixes it") {
  const std::vector<Change> changes{Change("a.ts").uses({"b.ts"}).hunk(1, 1, {"-a", "+b"}),
                                    Change("b.ts").old_mode("").hunk(0, 1, {"+b"})};
  const State state = after(changes, placed({0, 1}));
  REQUIRE(state.plan.size() == 2);
  CHECK(state.plan[0].problem == "needs #2 first · move it up: ctrl+k");
  CHECK(state.plan[1].problem.empty());
  CHECK(state.problems == 1);
  CHECK(after(changes, placed({1, 0})).problems == 0);
}

TEST_CASE("two commits that need each other are squashed, not moved") {
  const std::vector<Change> changes{Change("a.ts").uses({"b.ts"}).hunk(1, 1, {"-a", "+b"}),
                                    Change("b.ts").uses({"a.ts"}).hunk(1, 1, {"-c", "+d"})};
  const State state = after(changes, placed({0, 1}));
  REQUIRE(state.plan.size() == 2);
  CHECK(state.plan[0].problem == "needs #2, which needs it too · squash them: s on #2");
}

TEST_CASE("a commit that needs a left out hunk names it") {
  const std::vector<Change> changes{Change("a.ts").uses({"b.ts"}).hunk(1, 1, {"-a", "+b"}),
                                    Change("b.ts").old_mode("").hunk(0, 1, {"+b"}),
                                    Change("c.ts").hunk(1, 1, {"-c", "+d"})};
  const State state = after(changes, placed({1, 1, 0}),
                            {Move{.pieces = named(files_of(changes), {"b.ts:0"}), .to = left_out}});
  REQUIRE(state.plan.size() == 2);
  CHECK(state.plan[0].problem.empty());
  CHECK(state.plan[1].problem == "needs b.ts:0, which is left out · place it: ctrl+p in [2]");
  CHECK(state.problems == 1);
  REQUIRE(state.tree.size() == 3);
  CHECK(!state.tree[0].left_out);
  CHECK(state.tree[1].left_out);
  CHECK(!state.tree[2].left_out);
}

TEST_CASE("the file tree folds single folders and lists each file's commits") {
  const std::vector<Change> files{Change("src/tui/c.cpp").hunk(1, 1, {"+c"}),
                                  Change("src/core/a.cpp").hunk(1, 1, {"+a"}).hunk(9, 10, {"+b"}),
                                  Change("notes.txt").hunk(1, 1, {"+r"}),
                                  Change("src/core/b.cpp").hunk(1, 1, {"+b"}),
                                  Change("docs/guide/x.md").hunk(1, 1, {"+x"}),
                                  Change("src/core-old.cpp").hunk(1, 1, {"+o"}),
                                  Change("web/api/y.ts").hunk(1, 1, {"+y"}),
                                  Change("web/ui/z.ts").hunk(1, 1, {"+z"})};
  const State state = after(files, placed({0, 1, 2, 3, 0, 1, 2, 0, 1}));
  CHECK(state.tree ==
        std::vector<FileRow>{folder("docs/guide", 0), file("x.md", 1, {1}, 4),
                             file("notes.txt", 0, {3}, 2), folder("src", 0), folder("core", 1),
                             file("a.cpp", 2, {1, 2}, 1), file("b.cpp", 2, {0}, 3),
                             file("core-old.cpp", 1, {2}, 5), folder("tui", 1),
                             file("c.cpp", 2, {0}, 0), folder("web", 0), folder("api", 1),
                             file("y.ts", 2, {0}, 6), folder("ui", 1), file("z.ts", 2, {1}, 7)});
}

TEST_CASE("the file tree marks added, deleted and renamed files and unplaced hunks") {
  const std::vector<Change> files{Change("a.ts").old_mode("").hunk(0, 1, {"+a"}),
                                  Change("b.ts").new_mode("").hunk(1, 0, {"-b"}),
                                  Change("d.ts").from("c.ts").hunk(1, 1, {"-c", "+d"}),
                                  Change("e.ts").hunk(1, 1, {"-e", "+f"})};
  const State state = after(files, placed({0, 0, 0, 0}),
                            {Move{.pieces = named(files_of(files), {"e.ts:1"}), .to = unplaced}});
  REQUIRE(state.tree.size() == 4);
  CHECK(state.tree[0].change == 'M');
  CHECK(state.tree[0].unplaced);
  CHECK(state.tree[0].commits.empty());
  CHECK(state.tree[1].change == 'A');
  CHECK(state.tree[2].change == 'D');
  CHECK(state.tree[3].change == 'R');
  CHECK(!state.tree[3].unplaced);
  CHECK(state.problems == 1);
}

TEST_CASE("an empty change opens on nothing") {
  const State state = opened({}, {}, Plan{}, Style{});
  CHECK(state.plan.empty());
  CHECK(state.tree.empty());
  CHECK(state.at[plan_panel] == 0);
  CHECK(state.open == 0);
}
}
