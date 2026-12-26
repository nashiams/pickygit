#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/title/style.hpp"

namespace pickygit {
namespace {
History logged(const std::vector<std::pair<std::size_t, std::string>>& runs) {
  History history{};
  for (const auto& [times, subject] : runs) {
    for (std::size_t at = 0; at < times; ++at) {
      history.commits.push_back(Logged{.subject = subject, .files = {"src/a.cpp"}});
    }
  }
  return history;
}

bool shaped(const std::string& subject) { return style_of(logged({{1, subject}})).conventional; }

std::vector<std::string> files(std::size_t count) {
  std::vector<std::string> names;
  for (std::size_t at = 0; at < count; ++at) {
    names.push_back("f" + std::to_string(at) + ".ts");
  }
  return names;
}
}

TEST_CASE("titles are conventional when more than half of the subjects have the shape") {
  CHECK(!style_of(logged({{150, "fix: a"}, {150, "a"}})).conventional);
  CHECK(style_of(logged({{151, "fix: a"}, {149, "a"}})).conventional);
  CHECK(!style_of(History{}).conventional);
}

TEST_CASE("a scope counts when more than half of the shaped subjects have one") {
  CHECK(!style_of(logged({{4, "fix(core): a"}, {4, "fix: a"}})).scoped);
  CHECK(style_of(logged({{5, "fix(core): a"}, {4, "fix: a"}, {20, "a"}})).scoped);
  CHECK(!style_of(History{}).scoped);
}

TEST_CASE("a capital counts when more than half of all subjects start with one") {
  CHECK(!style_of(logged({{2, "Fix: a"}, {1, "add b"}, {1, ""}})).capital);
  CHECK(style_of(logged({{2, "Fix: a"}, {1, "Zap b (#12)"}, {1, "@c"}})).capital);
  CHECK(!style_of(logged({{3, "\xC3\x89t\xC3\xA9"}, {1, "Add"}})).capital);
  CHECK(style_of(logged({{1, "A"}, {1, "Z"}, {1, "a"}})).capital);
  CHECK(!style_of(logged({{1, "A"}, {1, "@"}, {1, "["}})).capital);
  CHECK(!style_of(logged({{1, "Fix a"}, {1, "iOS: fix b"}, {1, "eSLint"}})).capital);
}

TEST_CASE("only the eleven types count as a type, in any case, with an optional scope") {
  for (const std::string_view type : {"build", "chore", "ci", "docs", "feat", "fix", "perf",
                                      "refactor", "revert", "style", "test"}) {
    CAPTURE(type);
    CHECK(shaped(std::string(type) + ": a"));
    CHECK(shaped(std::string(type) + "(x): a"));
  }
  CHECK(shaped("FEAT: a"));
  CHECK(shaped("Fix(Core): a: b"));
  for (const std::string_view subject :
       {"feature: a", "fixes: a", "wip: a", ": a", "fix:a", "fix: ", "fix(x): ", "fix(): a",
        "fix(core: a", "fix core): a", "fix (core): a", "fix(core)x: a", "fix"}) {
    CAPTURE(subject);
    CHECK(!shaped(std::string(subject)));
  }
}

TEST_CASE("a pull request number at the end is dropped before the shape is read") {
  CHECK(!shaped("fix: (#1)"));
  CHECK(!shaped("fix: (#5890)"));
  CHECK(!shaped("fix(x): (#12)"));
  CHECK(shaped("fix: (#)"));
  CHECK(shaped("fix: (#1x)"));
  CHECK(shaped("fix: (#/)"));
  CHECK(shaped("fix: (#:)"));
  CHECK(shaped("fix: (#12"));
  CHECK(shaped("fix: a (#12)"));
  CHECK(shaped("fix: (#12) (#13)"));
  CHECK(!shaped("(#12)"));
}

TEST_CASE("commitlint or a commit.template with the shape makes titles conventional") {
  CHECK(style_of(History{.commits = {}, .commitlint = true, .template_line = ""}).conventional);
  for (const std::string_view line : {"feat(x): y", "feat: y", "Fix: y (#3)"}) {
    CAPTURE(line);
    CHECK(style_of(History{.commits = {}, .commitlint = false, .template_line = std::string(line)})
              .conventional);
  }
  for (const std::string_view line : {"Write a title", "feat:", "wip(x): y"}) {
    CAPTURE(line);
    CHECK(!style_of(History{.commits = {}, .commitlint = false, .template_line = std::string(line)})
               .conventional);
  }
  CHECK(!style_of(History{.commits = {}, .commitlint = true, .template_line = ""}).scoped);
}

TEST_CASE("the newest code commit that touched a file teaches its type, any shaped one a scope") {
  const History history{
      .commits = {{.subject = "docs(guide): a", .files = {"src/a.ts", "README.md"}},
                  {.subject = "fix(core): b (#7)", .files = {"src/a.ts"}},
                  {.subject = "feat(api): c", .files = {"src/a.ts", "lib/b.ts"}},
                  {.subject = "Refactor: d", .files = {"lib/b.ts", "lib/e.ts"}},
                  {.subject = "Perf(x): e", .files = {"lib/c.ts"}},
                  {.subject = "chore(y): f", .files = {"lib/d/f.ts"}},
                  {.subject = "Plain g", .files = {"lib/g.ts"}}},
      .commitlint = false,
      .template_line = ""};
  const Style style = style_of(history);
  CHECK(style.types == std::map<std::string, std::string>{{"src/a.ts", "fix"},
                                                          {"lib/b.ts", "feat"},
                                                          {"lib/e.ts", "refactor"},
                                                          {"lib/c.ts", "perf"}});
  CHECK(style.scopes ==
        std::map<std::string, std::pair<std::uint32_t, std::string>>{{"src/a.ts", {0, "guide"}},
                                                                     {"README.md", {0, "guide"}},
                                                                     {"src/", {0, "guide"}},
                                                                     {"", {0, "guide"}},
                                                                     {"lib/b.ts", {2, "api"}},
                                                                     {"lib/", {2, "api"}},
                                                                     {"lib/c.ts", {4, "x"}},
                                                                     {"lib/d/f.ts", {5, "y"}},
                                                                     {"lib/d/", {5, "y"}}});
}

TEST_CASE("a commit that touched more than 100 files teaches no type and no scope") {
  const Style hundred = style_of(History{.commits = {{.subject = "fix(a): b", .files = files(100)}},
                                         .commitlint = false,
                                         .template_line = ""});
  CHECK(hundred.types.size() == 100);
  CHECK(hundred.scopes.size() == 101);
  CHECK(hundred.types.at("f99.ts") == "fix");
  const Style over = style_of(History{.commits = {{.subject = "fix(a): b", .files = files(101)}},
                                      .commitlint = false,
                                      .template_line = ""});
  CHECK(over.types.empty());
  CHECK(over.scopes.empty());
  CHECK(over.conventional);
  CHECK(over.scoped);
}
}
