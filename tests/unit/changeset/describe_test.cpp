#include <doctest/doctest.h>

#include <array>
#include <string>
#include <vector>

#include "app/changeset.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"

namespace pickygit {
namespace {
const std::string pointer =
    "version https://git-lfs.github.com/spec/v1\noid sha256:" + std::string(64, '1') +
    "\nsize 12345\n";
const std::string uses_one = "import { one } from \"./one\";\n";

using Raw = std::array<std::string, 4>;

const std::string none(40, '0');
const std::string one(40, '1');
const std::string two(40, '2');
const Raw changed{"100644", "100644", one, two};
const Raw deleted{"100644", "000000", one, none};

struct Kind {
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
  return Kind{.binary = file.binary, .link = file.link, .whole = file.whole};
}

FileDiff at(const std::string& path) { return FileDiff{.old_path = path, .new_path = path}; }
}

TEST_CASE("a git lfs pointer is binary when it is what the file holds now, or held when deleted") {
  const std::vector<Case> cases{
      {"new pointer", changed, "", pointer, {.binary = true}},
      {"put into lfs", changed, uses_one, pointer, {.binary = true}},
      {"pointer changed", changed, pointer, pointer + "x 1\n", {.binary = true, .whole = true}},
      {"taken out of lfs", changed, pointer, uses_one, {.whole = true}},
      {"pointer deleted", deleted, pointer, "", {.binary = true, .whole = true}},
      {"text deleted", deleted, uses_one, "", {}},
      {"pointer further down", changed, "", "\n" + pointer, {}},
  };
  for (const Case& each : cases) {
    CAPTURE(each.name);
    const ChangedFile file =
        describe(at("src/app.ts"),
                 FileText{.raw = each.raw, .old_text = each.old_text, .new_text = each.new_text});
    CHECK(kind_of(file) == each.kind);
  }
}

TEST_CASE("a file git filters through lfs or calls binary is binary, and no other filter counts") {
  const FileDiff diff = at("src/app.ts");
  const Kind binary{.binary = true};
  CHECK(kind_of(describe(diff, FileText{.raw = changed, .new_text = uses_one, .filter = "lfs"})) ==
        binary);
  CHECK(kind_of(describe(diff, FileText{.raw = changed, .binary = true})) == binary);
  for (const std::string filter : {"", "unspecified", "crypt", "lfs2"}) {
    CAPTURE(filter);
    CHECK(kind_of(describe(
              diff, FileText{.raw = changed, .new_text = uses_one, .filter = filter})) == Kind{});
  }
}

TEST_CASE("a link is one by what it is now, or was when deleted, not by its name") {
  const auto kind_at = [](const std::string& path, const Raw& raw) {
    return kind_of(describe(at(path), FileText{.raw = raw}));
  };
  const Raw link{"120000", "120000", one, two};
  CHECK(kind_at("latest", link) == Kind{.link = true});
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

TEST_CASE("a file is large when it changes more than a mebibyte, on both sides together") {
  const auto large = [](std::size_t gone, std::size_t come) {
    FileDiff diff = at("data.json");
    diff.hunks.push_back(Hunk{
        .lines = {"-" + std::string(gone - 1, 'x'), " kept", "+" + std::string(come - 1, 'y')}});
    return describe(diff, FileText{.raw = changed}).large;
  };
  const std::size_t half = std::size_t{1} << 19;
  CHECK_FALSE(large(half, half));
  CHECK(large(half + 1, half));
  CHECK(large(half, half + 1));
}

TEST_CASE("a renamed file keeps both its paths and its new size") {
  const FileDiff diff{.old_path = "old/app.py", .new_path = "new/app.ts"};
  const ChangedFile file = describe(diff, FileText{.raw = changed, .new_bytes = 29});
  CHECK(kind_of(file) == Kind{});
  CHECK(file.diff.old_path == diff.old_path);
  CHECK(file.diff.new_path == diff.new_path);
  CHECK(file.new_bytes == 29);
}
}
