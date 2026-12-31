#include <doctest/doctest.h>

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

struct Kind {
  bool code{};
  bool binary{};
  bool link{};
  bool whole{};
  bool operator==(const Kind&) const = default;
};

struct Case {
  std::string name{};
  FileDiff diff{};
  std::string old_text{};
  std::string new_text{};
  Kind kind{};
};

Kind kind_of(const ChangedFile& file) {
  return Kind{.code = file.code, .binary = file.binary, .link = file.link, .whole = file.whole};
}

FileDiff changed_at(const std::string& path) {
  return FileDiff{.old_path = path, .new_path = path, .old_mode = "100644", .new_mode = "100644"};
}

FileDiff deleted_at(const std::string& path) {
  return FileDiff{.old_path = path, .new_path = path, .old_mode = "100644"};
}

std::vector<Import> imports_in(const std::string& path, const std::string& text) {
  return languages().imports_of(path, text).value_or(std::vector<Import>{});
}

std::optional<Modules> modules_of(const std::optional<Language>& language) {
  return language.transform([](const Language& known) { return known.modules; });
}
}

TEST_CASE("a git lfs pointer is binary when it is what the file holds now, or held when deleted") {
  const FileDiff changed = changed_at("src/app.ts");
  const FileDiff deleted = deleted_at("src/app.ts");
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
        describe(each.diff, FileText{.old_text = each.old_text, .new_text = each.new_text});
    CHECK(kind_of(file) == each.kind);
    CHECK(file.imports ==
          (each.kind.binary ? std::vector<Import>{} : imports_in("src/app.ts", each.new_text)));
    CHECK(file.old_imports ==
          (each.kind.binary ? std::vector<Import>{} : imports_in("src/app.ts", each.old_text)));
  }
}

TEST_CASE("a file git filters through lfs or calls binary is binary, and no other filter counts") {
  const FileDiff diff = changed_at("src/app.ts");
  const Kind binary{.binary = true};
  const Kind code{.code = true};
  CHECK(kind_of(describe(diff, FileText{.new_text = uses_one, .filter = "lfs"})) == binary);
  CHECK(kind_of(describe(diff, FileText{.binary = true})) == binary);
  for (const std::string filter : {"", "unspecified", "crypt", "lfs2"}) {
    CAPTURE(filter);
    CHECK(kind_of(describe(diff, FileText{.new_text = uses_one, .filter = filter})) == code);
  }
}

TEST_CASE("a link stays a link, whether or not its name looks like code") {
  const FileText text{.old_text = "../a", .new_text = "../b", .link = true};
  CHECK(kind_of(describe(changed_at("latest"), text)) == Kind{.link = true});
  CHECK(kind_of(describe(changed_at("latest.ts"), text)) == Kind{.code = true, .link = true});
}

TEST_CASE("a deleted file keeps the imports it had, and has none now") {
  const FileDiff diff = deleted_at("src/app.ts");
  const ChangedFile file = describe(diff, FileText{.old_text = uses_one});
  REQUIRE(!file.old_imports.empty());
  CHECK(file.old_imports == imports_in("src/app.ts", uses_one));
  CHECK(file.imports.empty());
  CHECK(file.diff == diff);
}

TEST_CASE("a renamed file is read on each side in the language and folder it has there") {
  FileDiff diff = changed_at("new/app.ts");
  diff.old_path = "old/app.py";
  const std::string python = "from .util import one\n";
  const ChangedFile file =
      describe(diff, FileText{.old_text = python, .new_text = uses_two, .new_bytes = 29});
  CHECK(kind_of(file) == Kind{.code = true});
  CHECK(modules_of(file.language) == Modules::script);
  CHECK(modules_of(file.old_language) == Modules::dotted);
  REQUIRE(!file.imports.empty());
  REQUIRE(!file.old_imports.empty());
  CHECK(file.imports == imports_in("new/app.ts", uses_two));
  CHECK(file.old_imports == imports_in("old/app.py", python));
  CHECK(file.diff == diff);
  CHECK(file.new_bytes == 29);
}

TEST_CASE("a file in no language pickygit reads is text that imports nothing") {
  const ChangedFile file = describe(changed_at("notes.txt"), FileText{.new_text = uses_one});
  CHECK(kind_of(file) == Kind{});
  CHECK(modules_of(file.language) == std::nullopt);
  CHECK(file.imports.empty());
}
}
