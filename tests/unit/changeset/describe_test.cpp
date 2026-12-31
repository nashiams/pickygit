#include <doctest/doctest.h>

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "app/changeset.hpp"
#include "core/diff/diff.hpp"
#include "core/imports/imports.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "lang/lang.hpp"

namespace pickygit {
namespace {
const std::string pointer =
    "version https://git-lfs.github.com/spec/v1\noid sha256:" + std::string(64, '1') +
    "\nsize 12345\n";
const std::string uses_one = "import { one } from \"./one\";\n";
const std::string uses_two = "import { two } from \"./two\";\n";

using Raw = std::array<std::string, 4>;

const std::string none(40, '0');
const std::string one(40, '1');
const std::string two(40, '2');
const Raw changed{"100644", "100644", one, two};
const Raw deleted{"100644", "000000", one, none};

struct Kind {
  bool code{};
  bool binary{};
  bool link{};
  bool whole{};
  bool operator==(const Kind&) const = default;
};

struct Case {
  std::string name{};
  Raw raw{};
  std::string old_text{};
  std::string new_text{};
  Kind kind{};
};

Kind kind_of(const ChangedFile& file) {
  return Kind{.code = file.code, .binary = file.binary, .link = file.link, .whole = file.whole};
}

FileDiff at(const std::string& path) { return FileDiff{.old_path = path, .new_path = path}; }

std::vector<Import> imports_in(const std::string& path, const std::string& text) {
  return languages().imports_of(path, text).value_or(std::vector<Import>{});
}

std::optional<Modules> modules_of(const std::optional<Language>& language) {
  return language.transform([](const Language& known) { return known.modules; });
}
}

TEST_CASE("a git lfs pointer is binary when it is what the file holds now, or held when deleted") {
  const std::vector<Case> cases{
      {"new pointer", changed, "", pointer, {.binary = true}},
      {"put into lfs", changed, uses_one, pointer, {.binary = true}},
      {"pointer changed", changed, pointer, pointer + "x 1\n", {.binary = true, .whole = true}},
      {"taken out of lfs", changed, pointer, uses_one, {.code = true, .whole = true}},
      {"pointer deleted", deleted, pointer, "", {.binary = true, .whole = true}},
      {"text deleted", deleted, uses_one, "", {.code = true}},
      {"pointer further down", changed, "", "\n" + pointer, {.code = true}},
  };
  for (const Case& each : cases) {
    CAPTURE(each.name);
    const ChangedFile file =
        describe(at("src/app.ts"),
                 FileText{.raw = each.raw, .old_text = each.old_text, .new_text = each.new_text});
    CHECK(kind_of(file) == each.kind);
    CHECK(file.imports ==
          (each.kind.binary ? std::vector<Import>{} : imports_in("src/app.ts", each.new_text)));
    CHECK(file.old_imports ==
          (each.kind.binary ? std::vector<Import>{} : imports_in("src/app.ts", each.old_text)));
  }
}

TEST_CASE("a file git filters through lfs or calls binary is binary, and no other filter counts") {
  const FileDiff diff = at("src/app.ts");
  const Kind binary{.binary = true};
  const Kind code{.code = true};
  CHECK(kind_of(describe(diff, FileText{.raw = changed, .new_text = uses_one, .filter = "lfs"})) ==
        binary);
  CHECK(kind_of(describe(diff, FileText{.raw = changed, .binary = true})) == binary);
  for (const std::string filter : {"", "unspecified", "crypt", "lfs2"}) {
    CAPTURE(filter);
    CHECK(kind_of(describe(
              diff, FileText{.raw = changed, .new_text = uses_one, .filter = filter})) == code);
  }
}

TEST_CASE("a link is one by what it is now, or was when deleted, not by its name") {
  const auto kind_at = [](const std::string& path, const Raw& raw) {
    return kind_of(describe(at(path), FileText{.raw = raw}));
  };
  const Raw link{"120000", "120000", one, two};
  CHECK(kind_at("latest", link) == Kind{.link = true});
  CHECK(kind_at("latest.ts", link) == Kind{.code = true, .link = true});
  CHECK(kind_at("lib", {"160000", "160000", one, two}) == Kind{.link = true});
  CHECK(kind_at("latest", {"120000", "000000", one, none}) == Kind{.link = true});
  CHECK(kind_at("latest", {"100644", "120000", one, two}) == Kind{.link = true});
  CHECK(kind_at("latest", {"120000", "100644", one, two}) == Kind{});
}

TEST_CASE("a file has the modes and ids git lists, and none on a side that isn't there") {
  const auto sides_of = [](const Raw& raw) {
    const FileDiff diff = describe(at("run.sh"), FileText{.raw = raw}).diff;
    return Raw{diff.old_mode, diff.new_mode, diff.old_id, diff.new_id};
  };
  const Raw renamed{"100755", "100755", one, one};
  CHECK(sides_of(renamed) == renamed);
  CHECK(sides_of({"000000", "100755", none, two}) == Raw{"", "100755", "", two});
  CHECK(sides_of({"100755", "000000", one, none}) == Raw{"100755", "", one, ""});
}

TEST_CASE("a deleted file keeps the imports it had, and has none now") {
  const ChangedFile file =
      describe(at("src/app.ts"), FileText{.raw = deleted, .old_text = uses_one});
  REQUIRE(!file.old_imports.empty());
  CHECK(file.old_imports == imports_in("src/app.ts", uses_one));
  CHECK(file.imports.empty());
}

TEST_CASE("a renamed file is read on each side in the language and folder it has there") {
  const FileDiff diff{.old_path = "old/app.py", .new_path = "new/app.ts"};
  const std::string python = "from .util import one\n";
  const ChangedFile file = describe(
      diff, FileText{.raw = changed, .old_text = python, .new_text = uses_two, .new_bytes = 29});
  CHECK(kind_of(file) == Kind{.code = true});
  CHECK(modules_of(file.language) == Modules::script);
  CHECK(modules_of(file.old_language) == Modules::dotted);
  REQUIRE(!file.imports.empty());
  REQUIRE(!file.old_imports.empty());
  CHECK(file.imports == imports_in("new/app.ts", uses_two));
  CHECK(file.old_imports == imports_in("old/app.py", python));
  CHECK(file.diff.old_path == diff.old_path);
  CHECK(file.diff.new_path == diff.new_path);
  CHECK(file.new_bytes == 29);
}

TEST_CASE("a file in no language pickygit reads is text that imports nothing") {
  const ChangedFile file =
      describe(at("notes.txt"), FileText{.raw = changed, .new_text = uses_one});
  CHECK(kind_of(file) == Kind{});
  CHECK(modules_of(file.language) == std::nullopt);
  CHECK(file.imports.empty());
}
}
