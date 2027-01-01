#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "changes.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"

namespace pickygit {
namespace {
Spot in(std::uint32_t commit) { return Spot{.held = Held::commit, .commit = commit}; }

Style conventional(bool scoped = false) {
  return Style{.conventional = true, .scoped = scoped, .capital = false, .types = {}, .scopes = {}};
}

std::string one(const std::vector<ChangedFile>& files, const Style& style = Style{}) {
  const std::vector<Slot> slots = slots_of(files);
  const Plan planned = placed(std::vector<std::uint32_t>(slots.size(), 0));
  const std::vector<std::string> titles = drafts(files, holdings(files, slots, planned), style);
  REQUIRE(titles.size() == 1);
  return titles.front();
}

std::vector<std::string> titled(const std::vector<ChangedFile>& files, const Plan& planned) {
  return drafts(files, holdings(files, slots_of(files), planned), Style{});
}

ChangedFile edit(const std::string& path, std::size_t lines = 1) {
  return Change(path).hunk(1, 1, std::vector<std::string>(lines, "+x"));
}

ChangedFile text(const std::string& path, std::size_t lines = 1) {
  return config(path).hunk(1, 1, std::vector<std::string>(lines, "+x"));
}

ChangedFile created(const std::string& path) { return added(path).hunk(0, 1, {"+a"}); }

ChangedFile new_asset(const std::string& path) { return asset(path).old_mode("").bytes(10); }
}

TEST_CASE("a draft says what happened to the main file, and names it without its extension") {
  CHECK(one({Change("src/parser.cpp").hunk(1, 1, {"-a", "+b"})}) == "update parser");
  CHECK(one({created("src/parser.cpp")}) == "add parser");
  CHECK(one({Change("src/parser.cpp").new_mode("").hunk(1, 0, {"-a"})}) == "remove parser");
  CHECK(one({Change("src/lexer.cpp").from("src/parser.cpp").hunk(1, 1, {"-a", "+b"})}) ==
        "rename lexer");
  CHECK(one({Change("src/lexer.cpp").from("src/parser.cpp")}) == "rename lexer");
  CHECK(one({Change("run.sh").new_mode("100755")}) == "update run");
  CHECK(one({Change("notes.txt").old_mode("").code(false)}) == "add notes");
  CHECK(one({text(".gitignore")}) == "update .gitignore");
  CHECK(one({text("Makefile")}) == "update Makefile");
  CHECK(one({text("a.tar.gz")}) == "update a.tar");
  CHECK(one({edit("src/caf\xC3\xA9.cpp")}) == "update caf\xC3\xA9");
  CHECK(one({edit("src/parser.cpp")}, Style{.conventional = false,
                                            .scoped = false,
                                            .capital = true,
                                            .types = {},
                                            .scopes = {}}) == "Update parser");
}

TEST_CASE("a file cut across commits is added in its first commit and removed in its last") {
  Plan made = placed({0});
  made.commits.resize(2);
  made.spots[0] = {in(1), in(0), in(0)};
  CHECK(titled({Change("src/parser.cpp").old_mode("").hunk(0, 1, {"+a", "+b", "+c"})}, made) ==
        std::vector<std::string>{"add parser", "update parser"});
  CHECK(titled({Change("src/parser.cpp").new_mode("").hunk(1, 0, {"-a", "-b", "-c"})}, made) ==
        std::vector<std::string>{"update parser", "remove parser"});
  CHECK(titled({Change("src/lexer.cpp")
                    .from("src/parser.cpp")
                    .hunk(1, 1, {"-a", "+b"})
                    .hunk(9, 9, {"-c", "+d"})},
               placed({1, 0})) == std::vector<std::string>{"rename lexer", "update lexer"});
}

TEST_CASE("each commit gets its own draft, and pieces outside commits count for none") {
  CHECK(titled({created("src/a.cpp"), created("src/b.cpp")}, placed({1, 0})) ==
        std::vector<std::string>{"add b", "add a"});
  Plan made = placed({0, 0});
  made.spots[0] = {Spot{.held = Held::unplaced}};
  made.spots[1] = {Spot{.held = Held::commit, .commit = 0}};
  CHECK(titled({edit("src/big.cpp", 9), edit("src/small.cpp")}, made) ==
        std::vector<std::string>{"update small"});
}

TEST_CASE("the main file has the most changed lines among code that isn't a test, then the rest") {
  const std::vector<ChangedFile> files{text("docs/guide.txt", 9), edit("src/parser_test.cpp", 5),
                                       edit("src/b.cpp"), edit("src/a.cpp")};
  CHECK(one(files) == "update a");
  std::vector<ChangedFile> more = files;
  more.push_back(Change("src/c.cpp").hunk(1, 1, {"-x", "+y"}));
  CHECK(one(more) == "update c");
  CHECK(one({text("docs/guide.txt", 6), edit("src/parser_test.cpp", 5)}) == "update guide");
  CHECK(one({text("docs/guide.txt", 4), edit("src/parser_test.cpp", 5)}) == "update parser_test");
  CHECK(one({edit("src/a.cpp", 3),
             Change("src/b.cpp").hunk(1, 1, {"+x", "+x"}).hunk(9, 9, {"+x", "+x"})}) == "update b");
}

TEST_CASE(
    "index, mod, lib, main and __init__ take their folder's name, a src folder its parent's") {
  CHECK(one({edit("pkg/router/index.ts")}) == "update router");
  CHECK(one({edit("crates/core/src/lib.rs")}) == "update core");
  CHECK(one({edit("crates/core/src/mod.rs")}) == "update core");
  CHECK(one({edit("app/src/cli/main.rs")}) == "update cli");
  CHECK(one({edit("src/main.rs")}) == "update main");
  CHECK(one({edit("src/app/main.rs")}) == "update app");
  CHECK(one({edit("app/websrc/mod.rs")}) == "update websrc");
  CHECK(one({edit("a/__init__.py")}) == "update a");
  CHECK(one({edit("main.go")}) == "update main");
  CHECK(one({edit("pkg/router/indexes.ts")}) == "update indexes");
  CHECK(one({edit("pkg/router/index.test.ts")}) == "update index.test");
}

TEST_CASE("an asset commit is named by its folder") {
  CHECK(one({new_asset("public/aa-fonts/a.woff"), new_asset("public/aa-fonts/b.woff")}) ==
        "add aa-fonts");
  CHECK(one({new_asset("public/aa-fonts/a.woff"), text("public/aa-fonts/OFL.txt", 3)}) ==
        "update OFL");
  CHECK(one({new_asset("public/aa-fonts/a.woff"), edit("src/fonts.ts")}) == "update fonts");
  CHECK(one({new_asset("logo.png")}) == "add logo");
  CHECK(one({new_asset("public/aa-fonts/a.woff")}, conventional()) == "feat: add aa-fonts");
}

TEST_CASE("a conventional draft's type: tests, docs, config, an added file, then what it learned") {
  CHECK(one({edit("src/parser_test.cpp")}, conventional()) == "test: update parser_test");
  CHECK(one({edit("docs/a_test.py")}, conventional()) == "test: update a_test");
  CHECK(one({edit("src/parser_test.cpp"), edit("src/parser.cpp")}, conventional()) ==
        "feat: update parser");
  CHECK(one({text("intro.md", 3), text("docs/guide.txt"), text("notes.rst"), text("a.adoc")},
            conventional()) == "docs: update intro");
  CHECK(one({text("a/docs/Makefile")}, conventional()) == "docs: update Makefile");
  const std::vector<std::pair<std::string, std::string>> chores{
      {"docsite/a.txt", "a"},      {"a/docsite/a.txt", "a"}, {"mydocs/a.txt", "a"},
      {"notes.markdown", "notes"}, {"a.mdx", "a"},           {".md", ".md"},
      {"doc/a.txt", "a"}};
  for (const auto& [path, name] : chores) {
    CAPTURE(path);
    CHECK(one({text(path)}, conventional()) == "chore: update " + name);
  }
  CHECK(one({Change("latest.ts").old_mode("").link(true)}, conventional()) == "chore: add latest");
  Style learned = conventional(true);
  learned.types = {{"src/parser.cpp", "fix"}, {"src/lexer.cpp", "perf"}};
  learned.scopes = {{"package.json", {0, "deps"}}, {"docs/MIGRATION.md", {1, "jsx"}}};
  CHECK(one({text("package.json")}, learned) == "chore: update package");
  CHECK(one({text("docs/MIGRATION.md")}, learned) == "docs(jsx): update MIGRATION");
  CHECK(one({text("package.json"), new_asset("assets/logo.png")}, learned) ==
        "feat(deps): update package");
  CHECK(one({new_asset("assets/logo.png"), new_asset("assets/icon.png")}, learned) ==
        "feat: add assets");
  CHECK(one({Change("db/migrations/002_users.sql").old_mode("").code(false).hunk(0, 1, {"+a"})},
            learned) == "feat: add 002_users");
  CHECK(one({edit("src/parser.cpp")}, learned) == "fix: update parser");
  CHECK(one({created("src/parser.cpp")}, learned) == "feat: add parser");
  CHECK(one({Change("src/lexer.cpp").from("src/parser.cpp").hunk(1, 1, {"-a", "+b"})}, learned) ==
        "fix: rename lexer");
  CHECK(one({edit("src/other.cpp")}, learned) == "feat: update other");
}

TEST_CASE("a scope is the newest one of the commit's files, else of their folders") {
  Style style = conventional(true);
  style.scopes = {{"src/a.cpp", {5, "old"}},
                  {"src/b.cpp", {2, "new"}},
                  {"src/", {1, "folder"}},
                  {"lib/", {3, "lib"}},
                  {"", {4, "root"}}};
  CHECK(one({edit("src/a.cpp"), edit("src/b.cpp")}, style) == "feat(new): update a");
  CHECK(one({edit("src/a.cpp")}, style) == "feat(old): update a");
  CHECK(one({edit("src/c.cpp")}, style) == "feat(folder): update c");
  CHECK(one({edit("lib/d.cpp"), edit("src/c.cpp")}, style) == "feat(folder): update d");
  CHECK(one({edit("lib/d.cpp")}, style) == "feat(lib): update d");
  CHECK(one({edit("lib/x/y.cpp")}, style) == "feat: update y");
  CHECK(one({edit("x.cpp")}, style) == "feat(root): update x");
  CHECK(one({Change("src/z.cpp").from("src/a.cpp").hunk(1, 1, {"-a", "+b"})}, style) ==
        "feat(old): rename z");
  style.scoped = false;
  CHECK(one({edit("src/a.cpp")}, style) == "feat: update a");
}

TEST_CASE("control characters in a draft become question marks") {
  CHECK(one({edit("src/a\x1F"
                  "b\x7F~ c.cpp")}) == "update a?b?~ c");
  Style style = conventional(true);
  style.scopes = {{"src/a.cpp", {0, "x\ty"}}};
  CHECK(one({edit("src/a.cpp")}, style) == "feat(x?y): update a");
}
}
