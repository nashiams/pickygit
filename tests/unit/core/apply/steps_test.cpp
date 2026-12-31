#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/apply/steps.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/trees.hpp"
#include "edits.hpp"

namespace pickygit {
namespace {
using Texts = std::map<std::uint32_t, BothTexts>;
using StepLines = std::vector<std::vector<std::string>>;

ChangedFile with_id(ChangedFile file) {
  file.diff.new_id = "id";
  return file;
}

std::string shown_entry(const Entry& entry) {
  return "+" + entry.path + " " + entry.mode + " " +
         (entry.id.empty() ? "'" + entry.text + "'" : entry.id + entry.text);
}

StepLines listed(const std::vector<ChangedFile>& files, const Plan& planned,
                 const Texts& texts = {}) {
  const TreeSteps built = tree_steps(files, slots_of(files), planned, texts);
  if (!built.cannot_split.empty()) {
    CHECK(built.steps.empty());
    return {{"wrong: " + built.cannot_split}};
  }
  StepLines all;
  for (const TreeStep& step : built.steps) {
    std::vector<std::string>& lines = all.emplace_back();
    for (const std::string& path : step.removed) {
      lines.push_back("-" + path);
    }
    for (const Entry& entry : step.entries) {
      lines.push_back(shown_entry(entry));
    }
  }
  return all;
}

Plan by_line(const std::vector<Spot>& spots, std::uint32_t commits) {
  return Plan{.commits = std::vector<Commit>(commits), .spots = {spots}};
}

const Texts swapped{{0, {.old_text = "a\nb\n", .new_text = "a\nc\n"}}};

Change swap_in(const std::string& path) { return Change(path).hunk(1, 1, {" a", "-b", "+c"}); }
}

TEST_CASE("a file that is all in one commit is named by its id, whatever it holds") {
  const std::vector<ChangedFile> files{
      with_id(swap_in("a.cpp")),
      with_id(added("new.cpp")),
      with_id(asset("logo.png")),
      with_id(Change("moved.cpp").from("old.cpp")),
      with_id(Change("run.sh").new_mode("100755")),
      with_id(Change("lib").old_mode("160000").new_mode("160000").link(true)),
      deleted("gone.cpp").hunk(1, 0, {"-a"})};
  CHECK(listed(files, placed({0, 0, 1, 1, 1, 2, 2})) ==
        StepLines{{"+a.cpp 100644 id", "+new.cpp 100644 id"},
                  {"-old.cpp", "+logo.png 100644 id", "+moved.cpp 100644 id", "+run.sh 100755 id"},
                  {"-gone.cpp", "+lib 160000 id"}});
}

TEST_CASE("a renamed file moves and takes its mode with its first piece") {
  const std::vector<ChangedFile> files{
      with_id(swap_in("new.sh").from("old.sh").new_mode("100755"))};
  CHECK(listed(files, by_line({in(1), in(0)}, 2), swapped) ==
        StepLines{{"-old.sh", "+new.sh 100755 'a\nb\nc\n'"}, {"+new.sh 100755 id"}});
  CHECK(listed(files, by_line({in(0), in(1)}, 2), swapped) ==
        StepLines{{"-old.sh", "+new.sh 100755 'a\n'"}, {"+new.sh 100755 id"}});
}

TEST_CASE("a new file is there from its first piece, a deleted one until its last") {
  const std::vector<ChangedFile> fresh{
      with_id(added("a.sh").new_mode("100755").hunk(0, 1, {"+a", "+b"}))};
  CHECK(listed(fresh, by_line({in(1), in(0)}, 2), {{0, {.old_text = "", .new_text = "a\nb\n"}}}) ==
        StepLines{{"+a.sh 100755 'b\n'"}, {"+a.sh 100755 id"}});
  const std::vector<ChangedFile> gone{
      deleted("a.sh").old_mode("100755").hunk(1, 0, {"-a", "-b", "-c"})};
  CHECK(listed(gone, by_line({in(0), in(2), in(1)}, 3),
               {{0, {.old_text = "a\nb\nc\n", .new_text = ""}}}) ==
        StepLines{{"+a.sh 100755 'b\nc\n'"}, {"+a.sh 100755 'b\n'"}, {"-a.sh"}});
}

TEST_CASE("what no commit holds makes one more step, and only then") {
  const std::vector<ChangedFile> files{with_id(swap_in("a.cpp")), with_id(added("b.cpp"))};
  CHECK(listed(files, placed({0, 1})).size() == 2);
  for (const Spot& spot : {left_out, unplaced}) {
    Plan planned = placed({0, 1});
    planned.spots[1] = {spot};
    CHECK(listed(files, planned) == StepLines{{"+a.cpp 100644 id"}, {}, {"+b.cpp 100644 id"}});
    planned.spots[0] = {in(1), spot};
    CHECK(listed(files, planned, swapped) ==
          StepLines{{}, {"+a.cpp 100644 'a\n'"}, {"+a.cpp 100644 id", "+b.cpp 100644 id"}});
  }
  CHECK(listed({}, Plan{}).empty());
}

TEST_CASE("a new path wins over the old one it can't live beside, as soon as it is in") {
  const std::vector<ChangedFile> folder{deleted("a").hunk(1, 0, {"-a", "-b"}),
                                        with_id(added("a/x.cpp")), with_id(added("a/y.cpp"))};
  const Texts text{{0, {.old_text = "a\nb\n", .new_text = ""}}};
  Plan planned = placed({0, 1, 2});
  planned.commits.resize(4);
  planned.spots[0] = {in(0), in(3)};
  CHECK(listed(folder, planned, text) ==
        StepLines{{"+a 100644 'b\n'"}, {"-a", "+a/x.cpp 100644 id"}, {"+a/y.cpp 100644 id"}, {}});
  planned.spots = {{in(1), in(3)}, {in(2)}, {in(1)}};
  CHECK(listed(folder, planned, text) ==
        StepLines{{}, {"-a", "+a/y.cpp 100644 id"}, {"+a/x.cpp 100644 id"}, {}});
  const std::vector<ChangedFile> file{
      with_id(added("a").hunk(0, 1, {"+a", "+b"})), deleted("a/x.cpp"), deleted("a/b/y.cpp"),
      with_id(Change("z.cpp").from("a/z.cpp")),     deleted("a.cpp"),   deleted("a0")};
  planned = placed({0, 0, 2, 2, 2, 2});
  planned.spots[0] = {in(1), in(2)};
  CHECK(listed(file, planned, {{0, {.old_text = "", .new_text = "a\nb\n"}}}) ==
        StepLines{{"-a/x.cpp"},
                  {"-a/b/y.cpp", "-a/z.cpp", "+a 100644 'a\n'"},
                  {"-a.cpp", "-a0", "+a 100644 id", "+z.cpp 100644 id"}});
}

TEST_CASE("a file that can't be written exactly is reported by its path") {
  const std::vector<ChangedFile> files{with_id(added("b.cpp")), with_id(swap_in("a.cpp"))};
  Plan planned = placed({0, 1});
  const auto text = [](const std::string& old_text, const std::string& new_text) {
    return Texts{{1, {.old_text = old_text, .new_text = new_text}}};
  };
  CHECK(listed(files, planned).size() == 2);
  planned.spots[1] = {in(0), in(1)};
  CHECK(listed(files, planned, text("a\nb\n", "a\nc\n")).size() == 2);
  const StepLines wrong{{"wrong: a.cpp"}};
  CHECK(listed(files, planned, text("a\nb\n", "a\nc")) == wrong);
  CHECK(listed(files, planned, text("a\nb\nd\n", "a\nc\n")) == wrong);
  CHECK(listed(files, planned) == wrong);
}

TEST_CASE("a file with no known id or mode is reported, a deleted one needs neither") {
  for (const ChangedFile& file : {ChangedFile(Change("a").from("b")),
                                  with_id(Change("a").from("b").old_mode("").new_mode("")),
                                  ChangedFile(Change("a").from("b").old_mode("").new_mode(""))}) {
    CHECK(listed({file}, placed({0})) == StepLines{{"wrong: a"}});
  }
  CHECK(listed({deleted("a")}, placed({0})) == StepLines{{"-a"}});
}

TEST_CASE("only a file whose pieces go in at different times needs its texts") {
  const std::vector<ChangedFile> files{Change("a.cpp").hunk(1, 1, {"-a", "+b"}).hunk(9, 9, {"+c"}),
                                       Change("b.cpp").hunk(1, 1, {"-a", "+b"}).hunk(9, 9, {"+c"}),
                                       Change("c.cpp").hunk(1, 1, {"-a", "+b"}).hunk(9, 9, {"+c"}),
                                       asset("d.png"), Change("e.cpp").hunk(1, 1, {"-a", "+b"})};
  Plan planned = placed({0, 0, 0, 1, 1, 1, 1, 0});
  const std::vector<Slot> slots = slots_of(files);
  CHECK(split_files(slots, planned) == std::vector<std::uint32_t>{1});
  planned.spots[7] = {in(1), left_out};
  planned.spots[4] = {left_out};
  planned.spots[5] = {unplaced};
  CHECK(split_files(slots, planned) == std::vector<std::uint32_t>{1, 4});
  planned.spots[5] = {in(1)};
  CHECK(split_files(slots, planned) == std::vector<std::uint32_t>{1, 2, 4});
}
}
