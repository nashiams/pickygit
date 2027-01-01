#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "changes.hpp"
#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
constexpr std::string_view none = " \u00B7 nothing later depends on it";

Spot in(std::uint32_t commit) { return Spot{.held = Held::commit, .commit = commit}; }

std::vector<Facts> noted(const std::vector<Change>& changes, const Plan& planned) {
  const std::vector<ChangedFile> files = files_of(changes);
  return facts(files, holdings(files, slots_of(files), planned), links_of(changes), {});
}

Facts one(const std::vector<Change>& files) {
  const std::vector<Facts> found =
      noted(files, placed(std::vector<std::uint32_t>(slots_of(files_of(files)).size(), 0)));
  REQUIRE(found.size() == 1);
  return found.front();
}

Facts alone(const std::string& line, bool flag = false) {
  return Facts{.lines = {line + std::string(none)}, .flag = flag, .reading = ReadingLevel::skim};
}

Facts closely(const std::string& line, bool flag = false) {
  return Facts{.lines = {line + std::string(none)}, .flag = flag, .reading = ReadingLevel::closely};
}

Facts sized(const std::string& line, const std::string& size, bool flag = false) {
  Facts stated = alone(line + size, flag);
  stated.size = size;
  return stated;
}

Change binary(const std::string& path, std::uint64_t bytes) {
  return Change(path).old_mode("").code(false).binary(true).bytes(bytes);
}

Change gone(const std::string& path) { return Change(path).new_mode("").hunk(1, 0, {"-a", "-b"}); }
}

TEST_CASE("a commit changes existing lines, or only adds lines") {
  CHECK(one({Change("a.cpp").hunk(1, 1, {"-a", "+b"})}) == closely("changes 1 existing line"));
  CHECK(one({Change("a.cpp").hunk(1, 1, {"-a", "-b", "+c"})}) ==
        closely("changes 2 existing lines"));
  CHECK(one({Change("a.cpp").hunk(1, 1, {"+a", " b"})}) == alone("only adds lines"));
  CHECK(one({Change("a.cpp").old_mode("").hunk(0, 1, {"+a"})}) == alone("only adds lines"));
}

TEST_CASE("deleted files are counted in the commit that ends them, not as changed lines") {
  CHECK(one({gone("a.cpp")}) == alone("deletes 1 file", true));
  CHECK(one({gone("a.cpp"), gone("b.cpp")}) == alone("deletes 2 files", true));
  CHECK(one({gone("a.cpp"), Change("c.cpp").hunk(1, 1, {"-a", "+b"})}) ==
        closely("deletes 1 file \u00B7 changes 1 existing line", true));
  CHECK(one({Change("x.txt").new_mode("").code(false)}) == alone("deletes 1 file", true));
  Plan made = placed({0});
  made.commits.resize(2);
  made.spots[0] = {in(0), in(1)};
  CHECK(noted({gone("a.cpp")}, made) ==
        std::vector<Facts>{closely("changes 1 existing line"), alone("deletes 1 file", true)});
  Plan cut = placed({0, 0});
  cut.commits.resize(2);
  cut.spots[1] = {in(0), in(1)};
  CHECK(noted({Change("a.cpp").hunk(1, 1, {"+a"}), gone("b.cpp")}, cut) ==
        std::vector<Facts>{closely("changes 1 existing line"), alone("deletes 1 file", true)});
}

TEST_CASE("with no line changed: renames, then mode changes, then empty files") {
  CHECK(one({Change("b.txt").from("a.txt").code(false)}) == alone("renames 1 file"));
  CHECK(one({Change("b.txt").from("a.txt"), Change("d.txt").from("c.txt")}) ==
        alone("renames 2 files"));
  CHECK(one({Change("b.sh").from("a.sh").new_mode("100755")}) == alone("renames 1 file"));
  CHECK(one({Change("b.txt").from("a.txt").hunk(1, 1, {"-a", "+b"})}) ==
        closely("changes 1 existing line"));
  CHECK(one({Change("run.sh").new_mode("100755")}) == alone("changes the mode of 1 file"));
  CHECK(one({Change("a.sh").new_mode("100755"), Change("b.sh").new_mode("100755")}) ==
        alone("changes the mode of 2 files"));
  CHECK(one({Change("x.txt").old_mode("").code(false)}) == alone("adds 1 empty file"));
  CHECK(one({Change("x.txt").old_mode("").code(false), Change("y.txt").old_mode("").code(false)}) ==
        alone("adds 2 empty files"));
}

TEST_CASE("binary files are counted with their size in KB, then in MB once it rounds to 1.0 MB") {
  CHECK(one({binary("a.png", 1178)}) == sized("1 binary file, ", "1.2 KB"));
  CHECK(one({binary("a.png", 51)}) == sized("1 binary file, ", "0.0 KB"));
  CHECK(one({binary("a.png", 52)}) == sized("1 binary file, ", "0.1 KB"));
  CHECK(one({binary("a.png", 1048524)}) == sized("1 binary file, ", "1023.9 KB"));
  CHECK(one({binary("a.png", 1048525)}) == sized("1 binary file, ", "1.0 MB"));
  CHECK(one({binary("a.png", 1048575)}) == sized("1 binary file, ", "1.0 MB"));
  CHECK(one({binary("a.png", 1048576)}) == sized("1 binary file, ", "1.0 MB", true));
  CHECK(one({binary("a.png", 31389555)}) == sized("1 binary file, ", "29.9 MB", true));
  CHECK(one({binary("a.png", 524288), binary("b.png", 524287)}) ==
        sized("2 binary files, ", "1.0 MB"));
  CHECK(one({binary("a.png", 524288), binary("b.png", 524288)}) ==
        sized("2 binary files, ", "1.0 MB", true));
  CHECK(one({binary("a.png", 51), Change("b.cpp").hunk(1, 1, {"+a"})}) ==
        sized("only adds lines \u00B7 1 binary file, ", "0.0 KB"));
  CHECK(one({Change("a.png").code(false).binary(true).bytes(1178)}) ==
        sized("1 binary file, ", "1.2 KB"));
}

TEST_CASE("a migration is flagged, and a new one says so in the commit that creates it") {
  const Change created =
      Change("db/migrations/1.sql").old_mode("").code(false).hunk(0, 1, {"+a", "+b"});
  CHECK(one({created}) == alone("new migration \u00B7 only adds lines", true));
  CHECK(one({Change("db/migrations/1.sql").code(false).hunk(1, 1, {"-a", "+b"})}) ==
        closely("changes 1 existing line", true));
  CHECK(one({Change("db/migrations/1.sql").new_mode("").code(false).hunk(1, 0, {"-a"})}) ==
        alone("deletes 1 file", true));
  CHECK(one({created, gone("a.cpp")}) == alone("new migration \u00B7 only adds lines", true));
  Plan made = placed({0});
  made.commits.resize(2);
  made.spots[0] = {in(1), in(0)};
  CHECK(noted({created}, made) ==
        std::vector<Facts>{alone("new migration \u00B7 only adds lines", true),
                           alone("only adds lines", true)});
  Plan late = placed({1, 0});
  late.spots[1] = {in(0), in(1)};
  CHECK(noted({Change("a.cpp").hunk(1, 1, {"+a"}), created}, late) ==
        std::vector<Facts>{alone("new migration \u00B7 only adds lines", true),
                           alone("only adds lines", true)});
  CHECK(one({Change("db/migrations/1.sql").code(false).hunk(1, 1, {"-a", "+b"}),
             Change("src/a.cpp").hunk(1, 1, {"+a"})}) == closely("changes 1 existing line", true));
}

TEST_CASE("later commits that wait for a commit, directly or not, depend on it") {
  const std::vector<Change> chain{Change("a.ts").hunk(1, 1, {"-a", "+b"}),
                                  Change("b.ts").uses({"a.ts"}).hunk(1, 1, {"+a"}),
                                  Change("c.ts").uses({"b.ts"}).hunk(1, 1, {"-a", "+b"})};
  CHECK(noted(chain, placed({0, 1, 2})) ==
        std::vector<Facts>{
            Facts{.lines = {"changes 1 existing line \u00B7 2 later commits depend on it"},
                  .flag = true,
                  .reading = ReadingLevel::closely,
                  .needs = {}},
            Facts{.lines = {"only adds lines \u00B7 1 later commit depends on it", "needs #1"},
                  .flag = false,
                  .reading = ReadingLevel::read,
                  .needs = {0}},
            Facts{.lines = {"changes 1 existing line" + std::string(none), "needs #2"},
                  .flag = false,
                  .reading = ReadingLevel::closely,
                  .needs = {1}}});
  CHECK(noted(chain, placed({0, 0, 0})) == std::vector<Facts>{closely("changes 2 existing lines")});
  const std::vector<Change> diamond{
      Change("a.ts").hunk(1, 1, {"+a"}), Change("b.ts").uses({"a.ts"}).hunk(1, 1, {"+a"}),
      Change("c.ts").uses({"a.ts"}).hunk(1, 1, {"+a"}),
      Change("d.ts").uses({"c.ts", "b.ts", "a.ts"}).hunk(1, 1, {"+a"})};
  CHECK(noted(diamond, placed({0, 1, 2, 3})) ==
        std::vector<Facts>{
            Facts{.lines = {"only adds lines \u00B7 3 later commits depend on it"},
                  .flag = false,
                  .reading = ReadingLevel::read,
                  .needs = {}},
            Facts{.lines = {"only adds lines \u00B7 1 later commit depends on it", "needs #1"},
                  .flag = false,
                  .reading = ReadingLevel::read,
                  .needs = {0}},
            Facts{.lines = {"only adds lines \u00B7 1 later commit depends on it", "needs #1"},
                  .flag = false,
                  .reading = ReadingLevel::read,
                  .needs = {0}},
            Facts{.lines = {"only adds lines" + std::string(none), "needs #1, #2, #3"},
                  .flag = false,
                  .reading = ReadingLevel::skim,
                  .needs = {0, 1, 2}}});
}

TEST_CASE("each commit counts only the lines of the hunks it holds") {
  CHECK(noted({Change("a.cpp").hunk(1, 1, {"-a", "+b"}).hunk(9, 9, {"-c", "-d", "+e"})},
              placed({0, 1})) == std::vector<Facts>{closely("changes 1 existing line"),
                                                    closely("changes 2 existing lines")});
}

TEST_CASE("the commits a commit needs are listed in order, once each") {
  const std::vector<Change> files{Change("a.ts").hunk(1, 1, {"+a"}),
                                  Change("b.ts").hunk(1, 1, {"+a"}),
                                  Change("d.ts").uses({"a.ts", "b.ts"}).hunk(1, 1, {"+a"})};
  CHECK(noted(files, placed({1, 0, 2})).back() ==
        Facts{.lines = {"only adds lines" + std::string(none), "needs #1, #2"},
              .flag = false,
              .reading = ReadingLevel::skim,
              .needs = {0, 1}});
}

TEST_CASE("a commit doesn't need itself or a later commit") {
  CHECK(noted({Change("a.ts").uses({"b.ts"}).hunk(1, 1, {"-a", "+b"}),
               Change("b.ts").hunk(1, 1, {"+a"})},
              placed({0, 1})) ==
        std::vector<Facts>{closely("changes 1 existing line"), alone("only adds lines")});
}

TEST_CASE("a file cut across commits is needed from each earlier commit that holds it") {
  const std::vector<Change> files{
      Change("a.ts").hunk(1, 1, {"+a"}).hunk(9, 9, {"+b"}).hunk(20, 20, {"+c"}),
      Change("b.ts").uses({"a.ts"}).hunk(1, 1, {"+a"})};
  CHECK(noted(files, placed({1, 0, 2, 2})) ==
        std::vector<Facts>{Facts{.lines = {"only adds lines \u00B7 1 later commit depends on it"},
                                 .flag = false,
                                 .reading = ReadingLevel::read,
                                 .needs = {}},
                           Facts{.lines = {"only adds lines \u00B7 1 later commit depends on it"},
                                 .flag = false,
                                 .reading = ReadingLevel::read,
                                 .needs = {}},
                           Facts{.lines = {"only adds lines" + std::string(none), "needs #1, #2"},
                                 .flag = false,
                                 .reading = ReadingLevel::skim,
                                 .needs = {0, 1}}});
}

TEST_CASE("a file that needs several files needs every earlier commit holding one of them") {
  const std::vector<Change> files{Change("a/u.py").hunk(1, 1, {"+a"}),
                                  Change("z/u.py").hunk(1, 1, {"+a"}),
                                  Change("m.py").uses({"a/u.py", "z/u.py"}).hunk(1, 1, {"+a"})};
  CHECK(noted(files, placed({1, 0, 2})).back() ==
        Facts{.lines = {"only adds lines" + std::string(none), "needs #1, #2"},
              .flag = false,
              .reading = ReadingLevel::skim,
              .needs = {0, 1}});
  CHECK(noted(files, placed({0, 0, 1})).back() ==
        Facts{.lines = {"only adds lines" + std::string(none), "needs #1"},
              .flag = false,
              .reading = ReadingLevel::skim,
              .needs = {0}});
  CHECK(noted(files, placed({2, 0, 1})) ==
        std::vector<Facts>{Facts{.lines = {"only adds lines \u00B7 1 later commit depends on it"},
                                 .flag = false,
                                 .reading = ReadingLevel::read,
                                 .needs = {}},
                           Facts{.lines = {"only adds lines" + std::string(none), "needs #1"},
                                 .flag = false,
                                 .reading = ReadingLevel::skim,
                                 .needs = {0}},
                           alone("only adds lines")});
}

TEST_CASE("pieces outside commits state no facts") {
  Plan made = placed({0, 0});
  made.spots[0] = {Spot{.held = Held::left_out}};
  CHECK(noted({gone("a.cpp"), Change("b.cpp").hunk(1, 1, {"+a"})}, made) ==
        std::vector<Facts>{alone("only adds lines")});
}

TEST_CASE("a commit with a wait that is lost says what it may not run before") {
  const std::vector<ChangedFile> files{Change("a.cpp").hunk(1, 1, {"+a"}),
                                       Change("b.cpp").hunk(1, 1, {"+b"})};
  const std::vector<Facts> found =
      facts(files, holdings(files, slots_of(files), placed({0, 1})), no_links(files),
            std::vector<OutOfOrder>{{.n = 1, .needs = 2}});
  CHECK(found[0].lines.back() == "may not run before #2");
  CHECK(found[1] == alone("only adds lines"));
}
}
