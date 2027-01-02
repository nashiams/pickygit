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
  const std::vector<std::string> titles = drafts(files, slots, planned, style);
  REQUIRE(titles.size() == 1);
  return titles.front();
}

std::vector<std::string> titled(const std::vector<ChangedFile>& files, const Plan& planned) {
  return drafts(files, slots_of(files), planned, Style{});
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
  CHECK(one({Change("notes.txt").old_mode("")}) == "add notes");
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

TEST_CASE("a title that names nothing but a changed file says which folder it is in") {
  CHECK(one({text("examples/naval/setup.toml")}) == "update setup in naval");
  CHECK(one({edit("cli/src/setup.rs")}) == "update setup in cli");
  CHECK(one({edit("setup/setup.rs")}) == "update setup");
  CHECK(one({text("setup.toml")}) == "update setup");
  CHECK(one({created("naval/setup.toml")}) == "add setup");
  CHECK(one({Change("naval/setup.toml").from("naval/old.toml")}) == "rename setup");
  const std::string name(56, 'a');
  CHECK(one({text("naval/" + name + ".md")}) == "update " + name + " in naval");
  CHECK(one({text("navals/" + name + ".md")}) == "update " + name);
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

TEST_CASE("the main file has the most changed lines, in any kind of file, and is a test last") {
  const std::vector<ChangedFile> files{text("docs/guide.txt", 2), edit("src/parser_test.cpp", 5),
                                       edit("src/b.cpp"), edit("src/a.cpp")};
  CHECK(one(files) == "update guide in docs");
  std::vector<ChangedFile> more = files;
  more.push_back(Change("src/c.cpp").hunk(1, 1, {"-x", "+y"}));
  CHECK(one(more) == "update guide in docs");
  more.push_back(Change("src/d.cpp").hunk(1, 1, {"-x", "+y", "+z"}));
  CHECK(one(more) == "update d");
  CHECK(one({edit("src/b.cpp"), edit("src/a.cpp")}) == "update a");
  CHECK(one({edit("src/parser_test.cpp", 5)}) == "update parser_test");
  CHECK(one({edit("src/a.cpp", 3),
             Change("src/b.cpp").hunk(1, 1, {"+x", "+x"}).hunk(9, 9, {"+x", "+x"})}) == "update b");
}

TEST_CASE("a name that history shows in four folders gives way to the name of its folder") {
  const Style learned = style_of(History{
      .commits = {Logged{.subject = "one", .files = {"a/handler.zig", "b/handler.zig", "main.go"}},
                  Logged{.subject = "fix: two", .files = {"b/c/handler.go", "cmd/main.go"}},
                  Logged{.subject = "six", .files = {"handler.zig", "cmd/main.go", "x/main.go"}}}});
  CHECK(one({edit("pkg/router/handler.odin")}, learned) == "update router");
  CHECK(one({edit("crates/core/src/handler.rs")}, learned) == "update core");
  CHECK(one({edit("app/websrc/handler.rs")}, learned) == "update websrc");
  CHECK(one({edit("src/handler.rs")}, learned) == "update handler");
  CHECK(one({edit("handler.zig")}, learned) == "update handler");
  CHECK(one({edit("pkg/router/handlers.zig")}, learned) == "update handlers in router");
  CHECK(one({edit("pkg/router/main.go")}, learned) == "update main in router");
  CHECK(one({edit("pkg/router/index.ts")}, learned) == "update index in router");
}

TEST_CASE("files that stand in one folder, or in a commit of over 100 files, make no name vague") {
  const auto after = [](const std::vector<std::string>& first, std::size_t more) {
    Logged last{.subject = "two", .files = {"c/handler.zig", "d/handler.zig"}};
    last.files.resize(more, "e/other.zig");
    return one({edit("pkg/router/handler.zig")},
               style_of(History{.commits = {Logged{.subject = "one", .files = first}, last}}));
  };
  CHECK(after({"a/handler.zig", "b/handler.zig"}, 2) == "update router");
  CHECK(after({"a/handler.zig", "b/handler.zig"}, 100) == "update router");
  CHECK(after({"a/handler.zig", "b/handler.zig"}, 101) == "update handler in router");
  CHECK(after({"a/handler.zig", "a/handler.go", "a/handler.zig"}, 2) == "update handler in router");
}

TEST_CASE("an asset commit is named by its folder") {
  CHECK(one({new_asset("public/aa-fonts/a.woff"), new_asset("public/aa-fonts/b.woff")}) ==
        "add aa-fonts");
  CHECK(one({new_asset("public/aa-fonts/a.woff"), text("public/aa-fonts/OFL.txt", 3)}) ==
        "update OFL in aa-fonts");
  CHECK(one({new_asset("public/aa-fonts/a.woff"), edit("src/fonts.ts")}) == "update fonts");
  CHECK(one({new_asset("logo.png")}) == "add logo");
  CHECK(one({new_asset("public/aa-fonts/a.woff")}, conventional()) == "feat: add aa-fonts");
}

TEST_CASE("without history a conventional draft's type is test for tests, and else feat") {
  CHECK(one({edit("src/parser_test.cpp")}, conventional()) == "test: update parser_test");
  CHECK(one({edit("docs/a_test.py")}, conventional()) == "test: update a_test in docs");
  CHECK(one({edit("src/parser_test.cpp", 5), edit("src/parser.cpp")}, conventional()) ==
        "feat: update parser");
  CHECK(one({text("intro.md")}, conventional()) == "feat: update intro");
}

TEST_CASE("a new file is a feature where its kind of file mostly gets a type of code change") {
  Style learned = conventional();
  for (const std::string type : {"feat", "fix", "perf", "refactor"}) {
    CAPTURE(type);
    learned.types = {{"zig", {{type, 1}}}};
    CHECK(one({created("src/pool.zig")}, learned) == "feat: add pool");
    CHECK(one({edit("src/pool.zig")}, learned) == type + ": update pool");
  }
  for (const std::string type : {"build", "chore", "ci", "docs", "revert", "style", "test"}) {
    CAPTURE(type);
    learned.types = {{"zig", {{type, 1}}}};
    CHECK(one({created("src/pool.zig")}, learned) == type + ": add pool");
  }
}

TEST_CASE("a draft's type is the one history gave most to files with its main file's ending") {
  Style learned = conventional();
  learned.types = {{"zig", {{"feat", 1}, {"fix", 3}}},
                   {"md", {{"docs", 9}, {"feat", 1}}},
                   {"lock", {{"chore", 1}, {"fix", 1}}},
                   {"Makefile", {{"build", 1}}},
                   {"gitignore", {{"chore", 1}}}};
  CHECK(one({edit("src/parser.zig")}, learned) == "fix: update parser");
  CHECK(one({created("src/parser.zig")}, learned) == "feat: add parser");
  CHECK(one({created("docs/guide.md")}, learned) == "docs: add guide");
  CHECK(one({text("docs/guide.md")}, learned) == "docs: update guide in docs");
  CHECK(one({text("flake.lock")}, learned) == "fix: update flake");
  CHECK(one({text("lib.d/Makefile")}, learned) == "build: update Makefile in lib.d");
  CHECK(one({text(".gitignore")}, learned) == "chore: update .gitignore");
  CHECK(one({edit("src/a.zig", 3), text("notes.md")}, learned) == "fix: update a");
  CHECK(one({edit("src/parser.zig"), edit("src/lexer.odin", 2)}, learned) == "feat: update lexer");
  CHECK(one({edit("test/parser.zig")}, learned) == "test: update parser in test");
  CHECK(one({text("test/notes.md", 2), edit("src/parser.zig")}, learned) == "fix: update parser");
}

TEST_CASE("a scope is the newest one of the main file, else of its folder, and none for a chore") {
  Style style = conventional(true);
  style.types = {{"json", {{"chore", 1}}}};
  style.scopes = {{"src/a.cpp", "file"}, {"src/", "folder"}, {"", "root"}, {"a.json", "deps"}};
  CHECK(one({edit("src/a.cpp"), edit("src/b.cpp")}, style) == "feat(file): update a");
  CHECK(one({edit("src/a.cpp"), edit("src/b.cpp", 2)}, style) == "feat(folder): update b");
  CHECK(one({edit("src/x/y.cpp")}, style) == "feat: update y in x");
  CHECK(one({edit("x.cpp")}, style) == "feat(root): update x");
  CHECK(one({Change("lib/z.cpp").from("src/a.cpp").hunk(1, 1, {"-a", "+b"})}, style) ==
        "feat(file): rename z");
  CHECK(one({text("a.json")}, style) == "chore: update a");
  style.scoped = false;
  CHECK(one({edit("src/a.cpp")}, style) == "feat: update a");
}

TEST_CASE("control characters in a draft become question marks") {
  CHECK(one({edit("src/a\x1F"
                  "b\x7F~ c.cpp")}) == "update a?b?~ c");
  CHECK(titled({edit("a.cpp"), edit("b\tc.cpp")}, placed({0, 1})) ==
        std::vector<std::string>{"update a", "update b?c"});
  Style style = conventional(true);
  style.scopes = {{"src/a.cpp", "x\ty"}};
  CHECK(one({edit("src/a.cpp")}, style) == "feat(x?y): update a");
}
}
