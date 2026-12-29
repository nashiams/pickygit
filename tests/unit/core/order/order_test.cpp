#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/imports/imports.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
TEST_CASE("b comes before a when a imports b") {
  const std::vector<ChangedFile> files{Change("a.cpp").uses({"b.cpp"}).hunk(1, 3),
                                       Change("b.cpp").hunk(1, 3)};
  CHECK(plan(files) == placed({1, 0}));
  CHECK(shown({Change("b.cpp"), Change("a.cpp").uses({"b.cpp"})}) == Shown{"b.cpp", "a.cpp"});
  CHECK(shown({Change("l.cpp").uses({"m.cpp"}).old_mode("120000"), Change("m.cpp")}) ==
        Shown{"m.cpp", "l.cpp"});
}

TEST_CASE("a chain of three goes from the last import to the first importer") {
  CHECK(shown({Change("a.cpp").uses({"b.cpp"}), Change("b.cpp").uses({"c.cpp"}),
               Change("c.cpp")}) == Shown{"c.cpp", "b.cpp", "a.cpp"});
  CHECK(shown({Change("c.cpp"), Change("a.cpp").uses({"b.cpp"}),
               Change("b.cpp").uses({"c.cpp"})}) == Shown{"c.cpp", "b.cpp", "a.cpp"});
  CHECK(shown({Change("a.cpp").uses({"c.cpp"}), Change("e.cpp"), Change("c.cpp").uses({"d.cpp"}),
               Change("d.cpp")}) == Shown{"d.cpp", "c.cpp", "a.cpp", "e.cpp"});
}

TEST_CASE("two files that import each other become one commit, placed by its first path") {
  CHECK(shown({Change("m.cpp"), Change("z.cpp").uses({"b.cpp"}),
               Change("b.cpp").uses({"z.cpp"})}) == Shown{"b.cpp z.cpp", "m.cpp"});
  CHECK(shown({Change("b.cpp").uses({"z.cpp"}), Change("z.cpp").uses({"b.cpp"}),
               Change("m.cpp")}) == Shown{"b.cpp z.cpp", "m.cpp"});
}

TEST_CASE("a three-file cycle is one commit, and the files around it keep their order") {
  const std::vector<ChangedFile> files{Change("a.cpp").uses({"m3.cpp"}),
                                       Change("m1.cpp").uses({"m2.cpp"}),
                                       Change("z.cpp"),
                                       Change("m2.cpp").uses({"m3.cpp", "z.cpp"}),
                                       Change("m3.cpp").uses({"m1.cpp"}),
                                       Change("b.cpp").uses({"a.cpp"})};
  CHECK(shown(files) == Shown{"z.cpp", "m1.cpp m2.cpp m3.cpp", "a.cpp", "b.cpp"});
  CHECK(shown({Change("p.cpp").uses({"q.cpp"}), Change("q.cpp").uses({"r.cpp"}),
               Change("r.cpp").uses({"p.cpp"}), Change("s.cpp").uses({"r.cpp"}),
               Change("r2.cpp").uses({"s.cpp"})}) == Shown{"p.cpp q.cpp r.cpp", "s.cpp", "r2.cpp"});
  CHECK(shown({Change("f0.go").uses({"f5.go"}), Change("f1.go").uses({"f2.go"}),
               Change("f2.go").uses({"f3.go"}), Change("f3.go").uses({"f4.go"}),
               Change("f4.go").uses({"f5.go"}), Change("f5.go").uses({"f1.go"}), Change("g.go")}) ==
        Shown{"f1.go f2.go f3.go f4.go f5.go", "f0.go", "g.go"});
}

TEST_CASE("a cycle waits for every file that any of its files imports") {
  CHECK(shown({config("a/0.json"), Change("a/p.cpp").uses({"a/q.cpp"}),
               Change("a/q.cpp").uses({"a/p.cpp", "z/z.cpp"}), Change("z/z.cpp")}) ==
        Shown{"a/0.json", "z/z.cpp", "a/p.cpp a/q.cpp"});
  CHECK(shown({config("a/0.json"), Change("a/q.cpp").uses({"a/p.cpp"}),
               Change("a/p.cpp").uses({"a/q.cpp", "z/z.cpp"}), Change("z/z.cpp")}) ==
        Shown{"a/0.json", "z/z.cpp", "a/p.cpp a/q.cpp"});
}

TEST_CASE("the same input gives the same order, whatever order it comes in") {
  const std::vector<ChangedFile> files{Change("src/a.cpp").uses({"src/c.cpp"}), Change("src/e.cpp"),
                                       Change("src/c.cpp").uses({"src/d.cpp"}),
                                       Change("src/d.cpp").uses({"src/c.cpp"})};
  const Shown expected{"src/c.cpp src/d.cpp", "src/a.cpp", "src/e.cpp"};
  CHECK(shown(files) == expected);
  CHECK(shown({files[3], files[1], files[0], files[2]}) == expected);
  CHECK(shown({files[2], files[0], files[3], files[1]}) == expected);
  CHECK(plan(files) == placed({1, 2, 0, 0}));
}

TEST_CASE("code that imports a migration lands after every migration, in base-name order") {
  CHECK(
      shown({config("db/migrations/2_b.sql"), Change("app/use.cpp").uses({"db/migrations/1_a.sql"}),
             Change("app/main.cpp").uses({"app/use.cpp"}), config("api/migrations/3_c.sql"),
             config("db/migrations/1_a.sql"), Change("app/zz.cpp")}) ==
      Shown{"app/zz.cpp", "db/migrations/1_a.sql", "db/migrations/2_b.sql",
            "api/migrations/3_c.sql", "app/use.cpp", "app/main.cpp"});
  CHECK(shown({config("migrations/1.sql"), Change("b.cpp"),
               Change("a.cpp").uses({"migrations/1.sql", "b.cpp"}), config("migrations/2.sql")}) ==
        Shown{"b.cpp", "migrations/1.sql", "migrations/2.sql", "a.cpp"});
}

TEST_CASE("code that imports code after the migrations is ordered among the commits there") {
  CHECK(shown({Change("z.py").uses({"a.py"}), Change("m.py").uses({"db/migrations/1.py"}),
               Change("a.py").uses({"db/migrations/1.py"}), Change("db/migrations/1.py")}) ==
        Shown{"db/migrations/1.py", "a.py", "m.py", "z.py"});
}

TEST_CASE("code that imports config or an asset keeps its place among the other code") {
  CHECK(shown({config("c.json"), Change("a.cpp").uses({"c.json"}), Change("b.cpp")}) ==
        Shown{"c.json", "a.cpp", "b.cpp"});
  CHECK(shown({config("c.json"), Change("z.cpp").uses({"c.json"}), Change("b.cpp")}) ==
        Shown{"c.json", "b.cpp", "z.cpp"});
  CHECK(shown({asset("i.png"), Change("a.cpp").uses({"i.png"}), Change("b.cpp")}) ==
        Shown{"mechanical: i.png", "a.cpp", "b.cpp"});
}

TEST_CASE("imports between migrations, or from config, leave rule 2's ends as they are") {
  CHECK(shown({Change("migrations/1_a.py").uses({"migrations/2_b.py"}), Change("migrations/2_b.py"),
               Change("app.py")}) == Shown{"app.py", "migrations/1_a.py", "migrations/2_b.py"});
  CHECK(shown({config("z.json").uses({"a.cpp"}), Change("a.cpp"), config("y.json")}) ==
        Shown{"y.json", "z.json", "a.cpp"});
  CHECK(shown({Change("migrations/1_a.py").uses({"app.py"}), Change("app.py").uses({"lib.py"}),
               Change("lib.py")}) == Shown{"lib.py", "app.py", "migrations/1_a.py"});
}

TEST_CASE("a commit merged with a migration keeps base-name order, whatever its code imports") {
  CHECK(shown({Change("c.py").uses({"db/migrations/1.py", "a/l.py"}),
               Change("db/migrations/1.py").uses({"c.py"}),
               Change("a/l.py").uses({"db/migrations/2.py"}), Change("db/migrations/2.py")}) ==
        Shown{"c.py db/migrations/1.py", "db/migrations/2.py", "a/l.py"});
}

TEST_CASE("an import finds a renamed file by its new path, and never a deleted file") {
  const ChangedFile gone = deleted("c/util.hpp");
  ChangedFile user = Change("b.cpp");
  user.imports.push_back({Candidate{.match = Match::suffix, .text = "util.hpp"}});
  CHECK(shown({Change("a/util.hpp"), user, gone}) == Shown{"a/util.hpp", "b.cpp", "c/util.hpp"});
  CHECK(shown({gone, user, Change("a/util.hpp")}) == Shown{"a/util.hpp", "b.cpp", "c/util.hpp"});
  const ChangedFile moved = added("d/pure.hpp").from("a/pure.hpp").new_mode("");
  CHECK(shown({Change("b.cpp").uses({"d/pure.hpp"}), moved}) == Shown{"d/pure.hpp", "b.cpp"});
  CHECK(shown({Change("b.cpp").uses({"a/pure.hpp"}), moved}) == Shown{"b.cpp", "d/pure.hpp"});
}

TEST_CASE("files inside a commit stay in path order, however many it holds") {
  std::vector<ChangedFile> files{deleted("lib")};
  std::string expected = "lib";
  for (const char tens : std::string{"0123"}) {
    for (const char ones : std::string{"0123456789"}) {
      const std::string path = std::string{"lib/"} + tens + ones + ".ts";
      files.push_back(added(path));
      expected += " " + path;
    }
  }
  CHECK(shown(files) == Shown{expected});
}

TEST_CASE("a hundred thousand files with no imports take path order" * doctest::timeout(60) *
          doctest::test_suite("heavy")) {
  Shown paths;
  for (const std::uint32_t at : std::views::iota(std::uint32_t{}, std::uint32_t{100000})) {
    paths.push_back("d" + std::to_string(at / 25) + "/f" + std::to_string(at) + ".go");
  }
  std::vector<ChangedFile> files;
  for (const std::string& path : paths | std::views::reverse) {
    files.push_back(added(path));
  }
  std::ranges::sort(paths);
  CHECK(shown(files) == paths);
}

TEST_CASE("a chain of thirty thousand imports goes from its last import" * doctest::timeout(60) *
          doctest::test_suite("heavy")) {
  Shown chain;
  std::vector<ChangedFile> files;
  for (const std::uint32_t at : std::views::iota(std::uint32_t{}, std::uint32_t{30000})) {
    chain.push_back("c" + std::to_string(at) + ".go");
    files.push_back(Change(chain.back()).uses({"c" + std::to_string(at + 1) + ".go"}));
  }
  std::ranges::reverse(chain);
  CHECK(shown(files) == chain);
}

TEST_CASE("an import whose candidate matches several files waits for each of them") {
  CHECK(shown({Change("a/u.py"), Change("m.py").tails({"u.py"}), Change("z/u.py")}) ==
        Shown{"a/u.py", "z/u.py", "m.py"});
}

TEST_CASE("the first candidate that matches wins, though a later one matches more files") {
  CHECK(shown({Change("m.py").tails({"none.py", "x/u.py", "u.py"}), Change("x/u.py"),
               Change("a/u.py")}) == Shown{"x/u.py", "a/u.py", "m.py"});
}

TEST_CASE("imports that match different files each wait for their own") {
  CHECK(shown({Change("x/u.py"), Change("y/u.py"), Change("a/v.py"), Change("b/v.py"),
               Change("m1.py").tails({"u.py"}), Change("m2.py").tails({"v.py"}),
               Change("m3.py").tails({"v.py"})}) ==
        Shown{"a/v.py", "b/v.py", "x/u.py", "y/u.py", "m1.py", "m2.py", "m3.py"});
}

TEST_CASE("a file whose import matches its own path depends on the other files it matches") {
  CHECK(shown({Change("a/u.py").tails({"u.py"}), Change("b/u.py").tails({"u.py"}),
               Change("c.py")}) == Shown{"a/u.py b/u.py", "c.py"});
  CHECK(shown({Change("a/u.py").tails({"u.py"}), Change("b/u.py"), Change("c.py")}) ==
        Shown{"b/u.py", "a/u.py", "c.py"});
}

TEST_CASE("a file whose first matching candidate matches only its own path waits for nothing") {
  CHECK(shown({Change("a.py"), Change("m.py").tails({"m.py", "z.py"}), Change("z.py")}) ==
        Shown{"a.py", "m.py", "z.py"});
}

TEST_CASE("a go import waits for the go files in its package folder") {
  ChangedFile importer = Change("cmd/main.go");
  importer.imports.push_back(
      {Candidate{.match = Match::package, .text = "example.com/m/internal/foo"}});
  CHECK(shown({importer, Change("internal/foo/a.go")}) ==
        Shown{"internal/foo/a.go", "cmd/main.go"});
}

TEST_CASE("a deleted go file goes after the old importer of its package") {
  ChangedFile importer = Change("cmd/main.go");
  importer.old_imports.push_back(
      {Candidate{.match = Match::package, .text = "example.com/m/a/foo"}});
  CHECK(shown({deleted("a/foo/a.go"), importer}) == Shown{"cmd/main.go", "a/foo/a.go"});
}

TEST_CASE("a file renamed from .go to .txt has left its package") {
  ChangedFile importer = Change("cmd/main.go");
  importer.imports.push_back({Candidate{.match = Match::package, .text = "example.com/m/z/foo"}});
  CHECK(shown({Change("z/foo/a.txt").from("z/foo/a.go"), importer}) ==
        Shown{"cmd/main.go", "z/foo/a.txt"});
}

TEST_CASE("ten thousand imports that match ten thousand same-named files follow them all" *
          doctest::timeout(60) * doctest::test_suite("heavy")) {
  Shown names;
  Shown importers;
  std::vector<ChangedFile> files;
  for (const std::uint32_t at : std::views::iota(std::uint32_t{100000}, std::uint32_t{110000})) {
    const std::string folder = "pkg" + std::to_string(at) + "/";
    names.push_back(folder + "utils.py");
    importers.push_back(folder + "mod.py");
    files.push_back(Change(names.back()));
    files.push_back(Change(importers.back()).tails({"utils.py", "utils/__init__.py"}));
  }
  names.push_back(importers.back());
  names.insert(names.end(), importers.begin(), importers.end() - 1);
  CHECK(shown(files) == names);
}

TEST_CASE("ten thousand uses of different items from same-named modules follow them all" *
          doctest::timeout(60) * doctest::test_suite("heavy")) {
  Shown names;
  Shown importers;
  std::vector<ChangedFile> files;
  for (const std::uint32_t at : std::views::iota(std::uint32_t{100000}, std::uint32_t{110000})) {
    const std::string crate = "c" + std::to_string(at) + "/src/";
    names.push_back(crate + "u.rs");
    importers.push_back(crate + "lib.rs");
    ChangedFile user = Change(importers.back());
    user.imports.push_back(
        {Candidate{.match = Match::module, .text = "crate::u::f" + std::to_string(at)}});
    files.push_back(Change(names.back()));
    files.push_back(user);
  }
  names.push_back(importers.back());
  names.insert(names.end(), importers.begin(), importers.end() - 1);
  CHECK(shown(files) == names);
}
}
