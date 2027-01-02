#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"

namespace pickygit {
namespace {
using Laid = std::vector<std::string>;

const std::vector<ChangedFile> files{
    Change("a.cpp").hunk(3, 3, {"-a", "+b", "+c"}).hunk(20, 21, {"+d"}),
    Change("b.cpp").hunk(7, 7, {"+x"}), Change("c.png").binary(true)};
const std::vector<Slot> slots = slots_of(files);

const Commit lower{.title = "feat: a",
                   .body = "why a",
                   .note = "first",
                   .comments = {{.text = "look"}},
                   .reviewed = true};
const Commit upper{.title = "fix: b",
                   .body = "why b",
                   .note = "second",
                   .comments = {{.text = "here", .on = Piece{.slot = 2}}},
                   .reviewed = true};

Plan start(std::vector<std::uint32_t> commit_of = {0, 0, 1, 1}) {
  Plan planned = placed(commit_of);
  planned.commits[0] = lower;
  planned.commits[1] = upper;
  return planned;
}

std::optional<Plan> after(const Edit& edit, const Plan& planned = start()) {
  return edited(slots, planned, edit);
}

Laid laid(const Edit& edit, const Plan& planned = start()) {
  return laid_out(files, after(edit, planned).value_or(Plan{}));
}

Move moving(const std::vector<std::string>& ids, Spot to) {
  return Move{.pieces = named(files, ids), .to = to};
}

std::vector<bool> marks(const Edit& edit) {
  std::vector<bool> reviewed;
  for (const Commit& commit : after(edit).value_or(Plan{}).commits) {
    reviewed.push_back(commit.reviewed);
  }
  return reviewed;
}
}

TEST_CASE("a piece moves to another commit, and a commit left with nothing goes away") {
  CHECK(laid(moving({"b.cpp:7"}, in(0))) == Laid{"#1 a.cpp:3 a.cpp:20 b.cpp:7", "#2 c.png:0"});
  CHECK(laid(moving({"a.cpp:20"}, in(1))) == Laid{"#1 a.cpp:3", "#2 a.cpp:20 b.cpp:7 c.png:0"});
  CHECK(laid(moving({"b.cpp:7/1"}, in(0))) == Laid{"#1 a.cpp:3 a.cpp:20 b.cpp:7", "#2 c.png:0"});
  const std::optional<Plan> joined = after(moving({"b.cpp:7", "c.png:0"}, in(0)));
  REQUIRE(joined);
  CHECK(laid_out(files, *joined) == Laid{"#1 a.cpp:3 a.cpp:20 b.cpp:7 c.png:0"});
  CHECK(joined->commits.size() == 1);
  CHECK(joined->commits[0].title == lower.title);
  CHECK_FALSE(after(moving({"b.cpp:7"}, in(2))));
  CHECK_FALSE(after(moving({"b.cpp:7"}, in(1))));
}

TEST_CASE("lines of a hunk move apart, and are one piece again when they meet") {
  const std::optional<Plan> cut = after(moving({"a.cpp:3/2"}, in(1)));
  REQUIRE(cut);
  CHECK(laid_out(files, *cut) == Laid{"#1 a.cpp:3/1,3 a.cpp:20", "#2 a.cpp:3/2 b.cpp:7 c.png:0"});
  const std::optional<Plan> back = after(moving({"a.cpp:3/2"}, in(0)), *cut);
  REQUIRE(back);
  CHECK(back->spots == start().spots);
  CHECK(laid(moving({"a.cpp:3/1,3"}, in(1)), *cut) ==
        Laid{"#1 a.cpp:20", "#2 a.cpp:3 b.cpp:7 c.png:0"});
}

TEST_CASE("a new commit goes below the one it is made from, or on top") {
  const std::vector<Piece> pieces = named(files, {"b.cpp:7"});
  CHECK(laid(MoveToNew{.pieces = pieces, .below = 0}) ==
        Laid{"#1 b.cpp:7", "#2 a.cpp:3 a.cpp:20", "#3 c.png:0"});
  CHECK(laid(MoveToNew{.pieces = pieces, .below = 1}) ==
        Laid{"#1 a.cpp:3 a.cpp:20", "#2 b.cpp:7", "#3 c.png:0"});
  const std::optional<Plan> top = after(MoveToNew{.pieces = pieces, .below = 2});
  REQUIRE(top);
  CHECK(laid_out(files, *top) == Laid{"#1 a.cpp:3 a.cpp:20", "#2 c.png:0", "#3 b.cpp:7"});
  CHECK(top->commits[1].title == upper.title);
  CHECK(top->commits[2] == Commit{});
  CHECK_FALSE(after(MoveToNew{.pieces = pieces, .below = 3}));
  CHECK_FALSE(after(MoveToNew{.pieces = {}, .below = 1}));
}

TEST_CASE("pieces are unplaced or left out, and placed again") {
  CHECK(laid(moving({"a.cpp:20", "c.png:0"}, unplaced)) ==
        Laid{"#1 a.cpp:3", "#2 b.cpp:7", "unplaced a.cpp:20 c.png:0"});
  CHECK(laid(moving({"a.cpp:3/1"}, left_out)) ==
        Laid{"#1 a.cpp:3/2-3 a.cpp:20", "#2 b.cpp:7 c.png:0", "left out a.cpp:3/1"});
  CHECK(after(moving({"a.cpp:20"}, Spot{.held = Held::unplaced, .commit = 2})) ==
        after(moving({"a.cpp:20"}, unplaced)));
  const std::optional<Plan> out = after(moving({"a.cpp:3"}, left_out));
  REQUIRE(out);
  CHECK(laid(moving({"a.cpp:3"}, in(1)), *out) ==
        Laid{"#1 a.cpp:20", "#2 a.cpp:3 b.cpp:7 c.png:0"});
}

TEST_CASE("squash joins a commit into the one below; fixup keeps the lower words") {
  const std::optional<Plan> squashed = after(Squash{.commit = 1});
  REQUIRE(squashed);
  CHECK(laid_out(files, *squashed) == Laid{"#1 a.cpp:3 a.cpp:20 b.cpp:7 c.png:0"});
  CHECK(squashed->commits ==
        std::vector<Commit>{Commit{.title = "feat: a",
                                   .body = "why a\n\nfix: b\n\nwhy b",
                                   .note = "first\n\nsecond",
                                   .comments = {lower.comments[0], upper.comments[0]},
                                   .reviewed = false}});
  const std::optional<Plan> fixed = after(Squash{.commit = 1, .keep_lower = true});
  REQUIRE(fixed);
  CHECK(fixed->commits[0].body == "why a");
  CHECK(fixed->commits[0].note == "first\n\nsecond");
  CHECK(fixed->commits[0].comments.size() == 2);
  Plan drafts = start();
  drafts.commits[0].body = "";
  drafts.commits[1].title = "";
  CHECK(after(Squash{.commit = 1}, drafts).value_or(Plan{}).commits[0].body == "why b");
  CHECK_FALSE(after(Squash{.commit = 0}));
  CHECK_FALSE(after(Squash{.commit = 2}));
}

TEST_CASE("swap trades a commit with the one above it") {
  const std::optional<Plan> swapped = after(Swap{.lower = 0});
  REQUIRE(swapped);
  CHECK(laid_out(files, *swapped) == Laid{"#1 b.cpp:7 c.png:0", "#2 a.cpp:3 a.cpp:20"});
  CHECK(swapped->commits == std::vector<Commit>{upper, lower});
  CHECK_FALSE(after(Swap{.lower = 1}));
  CHECK(laid(Swap{.lower = 1}, start({0, 0, 1, 2})) ==
        Laid{"#1 a.cpp:3 a.cpp:20", "#2 c.png:0", "#3 b.cpp:7"});
}

TEST_CASE("reword, note, comment and mark change one commit's words") {
  const std::optional<Plan> reworded = after(Reword{.commit = 1, .title = "fix: c", .body = ""});
  REQUIRE(reworded);
  CHECK(reworded->commits[1].title == "fix: c");
  CHECK(reworded->commits[1].body == "");
  CHECK(after(Reword{.commit = 0}).value_or(Plan{}).commits[0].title == "");
  CHECK_FALSE(after(Reword{.commit = 0, .title = lower.title, .body = lower.body}));
  CHECK_FALSE(after(Reword{.commit = 2, .title = "x"}));
  CHECK(after(SetNote{.commit = 1, .note = "n"}).value_or(Plan{}).commits[1].note == "n");
  CHECK_FALSE(after(SetNote{.commit = 2, .note = "n"}));
  const Comment comment{.text = "why", .on = Piece{.slot = 0, .lines = {1}}};
  CHECK(after(AddComment{.commit = 0, .comment = comment}).value_or(Plan{}).commits[0].comments ==
        std::vector<Comment>{lower.comments[0], comment});
  CHECK_FALSE(after(AddComment{.commit = 2, .comment = comment}));
  CHECK(marks(MarkReviewed{.commit = 1, .reviewed = false}) == std::vector<bool>{true, false});
  CHECK_FALSE(after(MarkReviewed{.commit = 1, .reviewed = true}));
  CHECK_FALSE(after(MarkReviewed{.commit = 2, .reviewed = false}));
}

TEST_CASE("a title belongs to who wrote it last, and a squash keeps the lower one's") {
  const auto agents = [](const Edit& edit, const Plan& planned) {
    std::vector<bool> titled;
    for (const Commit& commit : after(edit, planned).value_or(Plan{}).commits) {
      titled.push_back(commit.agent_titled);
    }
    return titled;
  };
  const Edit told = Reword{.commit = 0, .title = lower.title, .body = lower.body, .agent = true};
  CHECK(agents(told, start()) == std::vector<bool>{true, false});
  const Plan agent = after(told).value_or(Plan{});
  CHECK(agents(SetNote{.commit = 1, .note = "x"}, agent) == std::vector<bool>{true, false});
  CHECK(agents(Swap{.lower = 0}, agent) == std::vector<bool>{false, true});
  CHECK(agents(Squash{.commit = 1}, agent) == std::vector<bool>{true});
  CHECK(agents(Reword{.commit = 0, .title = "x"}, agent) == std::vector<bool>{false, false});
}

TEST_CASE("an edit to a commit's pieces clears its mark; words and order keep it") {
  CHECK(marks(moving({"a.cpp:20"}, in(1))) == std::vector<bool>{false, false});
  CHECK(marks(moving({"a.cpp:20"}, unplaced)) == std::vector<bool>{false, true});
  CHECK(marks(moving({"b.cpp:7"}, left_out)) == std::vector<bool>{true, false});
  CHECK(marks(MoveToNew{.pieces = named(files, {"a.cpp:20"}), .below = 2}) ==
        std::vector<bool>{false, true, false});
  CHECK(marks(Reword{.commit = 0, .title = "x"}) == std::vector<bool>{true, true});
  CHECK(marks(SetNote{.commit = 0, .note = "x"}) == std::vector<bool>{true, true});
  CHECK(marks(AddComment{.commit = 0, .comment = {.text = "x"}}) == std::vector<bool>{true, true});
  CHECK(marks(Swap{.lower = 0}) == std::vector<bool>{true, true});
  CHECK(marks(Squash{.commit = 1}) == std::vector<bool>{false});
}

TEST_CASE("undo replays the edits that stand; redo goes until a new edit") {
  const SavedPlan saved{.base = "b", .tree = "t", .version = 1, .plan = start()};
  EditHistory history{.now = saved, .start = saved.plan, .done = {}, .undone = {}};
  const Edit first = moving({"b.cpp:7"}, in(0));
  const Edit second = Reword{.commit = 0, .title = "x"};
  const Plan one = after(first).value_or(Plan{});
  const Plan two = after(second, one).value_or(Plan{});
  CHECK_FALSE(take_step(slots, history, Undo{}));
  CHECK_FALSE(take_step(slots, history, Redo{}));
  CHECK(take_step(slots, history, first));
  CHECK(take_step(slots, history, second));
  CHECK(history.now.plan == two);
  CHECK(take_step(slots, history, Undo{}));
  CHECK(history.now.plan == one);
  CHECK(take_step(slots, history, Redo{}));
  CHECK(history.now.plan == two);
  CHECK_FALSE(take_step(slots, history, Redo{}));
  CHECK(take_step(slots, history, Undo{}));
  CHECK(take_step(slots, history, Undo{}));
  CHECK(history.now.plan == start());
  CHECK(history.now.version == 7);
  CHECK_FALSE(take_step(slots, history, Undo{}));
  CHECK(take_step(slots, history, Redo{}));
  CHECK_FALSE(take_step(slots, history, first));
  CHECK(history.now.version == 8);
  CHECK(take_step(slots, history, Redo{}));
  CHECK(take_step(slots, history, Undo{}));
  CHECK(take_step(slots, history, SetNote{.commit = 0, .note = "n"}));
  CHECK_FALSE(take_step(slots, history, Redo{}));
  CHECK(history.now.version == 11);
  CHECK(history.now.plan.commits[0].note == "n");
}

TEST_CASE("words and marks replay as they were made; a move that empties a commit drops it") {
  std::vector<Edit> edits{
      MarkReviewed{.commit = 0, .reviewed = false}, SetNote{.commit = 1, .note = "n"},
      AddComment{.commit = 0, .comment = {.text = "x"}}, Reword{.commit = 1, .title = "fix: c"}};
  Plan made = start();
  for (const Edit& edit : edits) {
    made = after(edit, made).value_or(Plan{});
  }
  CHECK(replayed(slots, start(), edits) == made);
  CHECK(made.spots == start().spots);
  edits.emplace_back(moving({"b.cpp:7", "c.png:0"}, in(0)));
  edits.emplace_back(Reword{.commit = 1, .title = "gone"});
  edits.emplace_back(Reword{.commit = 0, .title = "kept"});
  const Plan replay = replayed(slots, start(), edits);
  CHECK(laid_out(files, replay) == Laid{"#1 a.cpp:3 a.cpp:20 b.cpp:7 c.png:0"});
  REQUIRE(replay.commits.size() == 1);
  CHECK(replay.commits[0].title == "kept");
}

TEST_CASE("carried over, whole files stay, lines past a deleted one move up, comments follow") {
  const auto noted = [](Commit commit, const std::vector<Comment>& comments) {
    commit.comments = comments;
    return commit;
  };
  const auto with = [](const std::vector<std::string>& lines) {
    return std::vector<ChangedFile>{Change("a.png").binary(true), Change("b.png").binary(true),
                                    Change("n.txt").hunk(10, 10, lines)};
  };
  const std::vector<ChangedFile> before = with({"+1", "+2", "+3", "+4", "+5", "+6"});
  const std::vector<ChangedFile> now = with({"+1", "+2", "+4", "+5", "+6"});
  const Plan planned{
      .commits = {noted(lower, {{.text = "here", .on = Piece{.slot = 2, .lines = {4}}},
                                {.text = "gone", .on = Piece{.slot = 2, .lines = {2}}}}),
                  upper, Commit{.title = "three", .reviewed = true}},
      .spots = {{in(0)}, {in(1)}, {in(0), in(0), in(2), unplaced, left_out, left_out}}};
  const std::vector<FileDiff> moved{FileDiff{
      .old_path = "n.txt",
      .new_path = "n.txt",
      .old_mode = "100644",
      .new_mode = "100644",
      .hunks = {Hunk{
          .old_start = 12, .old_count = 1, .new_start = 11, .new_count = 0, .lines = {"-3"}}}}};
  const Plan next = carried(before, planned, moved, now);
  CHECK(laid_out(now, next) == Laid{"#1 a.png:0 n.txt:10/1-2", "#2 b.png:0", "unplaced n.txt:10/3",
                                    "left out n.txt:10/4-5"});
  CHECK(next.commits ==
        std::vector<Commit>{noted(lower, {{.text = "here", .on = Piece{.slot = 2, .lines = {3}}},
                                          {.text = "gone"}}),
                            noted(upper, {{.text = "here"}})});
}
}
