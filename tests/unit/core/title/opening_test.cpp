#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"

namespace pickygit {
namespace {
std::vector<std::string> titled(const std::vector<ChangedFile>& files, const Plan& planned,
                                const Style& style = Style{}) {
  return drafts(files, slots_of(files), planned, style);
}

std::string one(const std::vector<ChangedFile>& files, const Style& style = Style{}) {
  const Plan planned = placed(std::vector<std::uint32_t>(slots_of(files).size(), 0));
  return titled(files, planned, style).front();
}

std::string tools(const std::vector<std::string>& lines, const std::string& old_text) {
  return one({Change("src/tools.zig").hunk(4, 4, lines).over(old_text)});
}
}

TEST_CASE("a title names what most of the changed lines say, in any language") {
  CHECK(tools({"-  retry(5);", "+  wait(9);", "+  retry(9);"}, "retry(5); wait") ==
        "update retry in tools");
  CHECK(tools({"+  z(qty, qty, qty)", "+  cart_total()", "+  cart_total()"}, "") ==
        "add cart_total to tools");
}

TEST_CASE(
    "of names on as many lines the first wins, and in a hunk an added one is before a removed") {
  CHECK(tools({"+  open_cart()", "+  zip_order()"}, "") == "add open_cart to tools");
  CHECK(tools({"+  zip(open(1))"}, "") == "add zip to tools");
  CHECK(tools({"-  interval()", "+  gamma()"}, "interval gamma interval") ==
        "update gamma in tools");
  CHECK(one({Change("src/tools.zig")
                 .hunk(1, 1, {"-interval()", "+1"})
                 .hunk(9, 9, {"+gamma()"})
                 .over("interval")}) == "remove interval from tools");
  CHECK(one({Change("src/cli.zig").hunk(1, 1, {"+gamma"}).over(""),
             Change("src/tools.zig").hunk(1, 1, {"+wait()", "+gamma()", "+1"}).over(""),
             Change("src/wait.zig").hunk(1, 1, {"+wait"}).over("")}) == "add wait to tools");
}

TEST_CASE("only a word that the text uses as a name can be in a title") {
  const auto said = [](const std::string& line) { return tools({"+" + line}, ""); };
  for (const std::string line : {"  x.wait(5)", "a wait = 5", "wait=5", "a wait<b",
                                 "#include <wait>", "wait: 5", "  - wait: 5", "\t\"wait: 5"}) {
    CAPTURE(line);
    CHECK(said(line) == "add wait to tools");
  }
  CHECK(said("then wait_all here") == "add wait_all to tools");
  CHECK(said("then waitAll here") == "add waitAll to tools");
  for (const std::string line :
       {"then wait here", "go and wait.", "\"wait\"", "(wait)", "a wait: 5", "then WAIT",
        "then Wait", "first-wait = 5", "--wait = 5", "wait-time = 5"}) {
    CAPTURE(line);
    CHECK(said(line) == "update tools");
  }
  CHECK(said("tools(5) ools") == "update tools");
  CHECK(tools({"-wait(5)", "+6"}, "wait") == "remove wait from tools");
  CHECK(tools({"+  retry(5)", "+ then wait", "+ and wait"}, "") == "add retry to tools");
  CHECK(tools({"+  retry(5)", "+ then wait", "+  wait(5)"}, "") == "add wait to tools");
}

TEST_CASE("a line of more than 500 letters names nothing") {
  const auto with = [](std::size_t digits) {
    return tools({"+wait(" + std::string(digits, '1')}, "");
  };
  CHECK(with(494) == "add wait to tools");
  CHECK(with(495) == "update tools");
}

TEST_CASE("a definition that is new or gone comes before a name on more lines") {
  const auto with = [](const std::string& line) {
    return tools({"+" + line, "+  wait(1)", "+  wait(2)"}, "");
  };
  for (const std::string line : {"fn take(a) {", "  def take(a):", "pub fn take("}) {
    CAPTURE(line);
    CHECK(with(line) == "add take to tools");
  }
  for (const std::string line : {"take(", "x.take(a) {", "a = take(b) {", "it 'can take(b) {",
                                 "if (take(a)) {", "var take= {", "return take(a)"}) {
    CAPTURE(line);
    CHECK(with(line) == "add wait to tools");
  }
  CHECK(tools({"-fn take(a) {", "-  wait(1)", "-  wait(2)"}, "take wait wait wait") ==
        "remove take from tools");
  CHECK(tools({"-fn take(a) {", "+fn take(a, b) {", "+  wait(1)", "+  wait(2)", "+  wait(3)"},
              "take") == "add wait to tools");
  CHECK(tools({"+fn take(a) {", "+fn drop(a) {", "+  drop(b)"}, "") == "add drop to tools");
}

TEST_CASE("the title of a large change only names the file") {
  CHECK(one({Change("data.js").hunk(4, 4, {"+  backoff(5);"}).large(true).over("retry")}) ==
        "update data");
}

TEST_CASE(
    "a name the file did not have is added to it, and one it has no more is removed from it") {
  CHECK(tools({"+  backoff(retry);", "+  backoff(5);"}, "retry") == "add backoff to tools");
  CHECK(tools({"-  backoff(5);", "+  6;"}, "backoff(5);") == "remove backoff from tools");
  CHECK(tools({"-  backoff(5);", "+  6;"}, "backoff(5); backoff") == "update backoff in tools");
  CHECK(tools({"-  backoff(5);", "+  backoff(6);"}, "backoff(5);") == "update backoff in tools");
  CHECK(tools({"-  backoff() backoff", "+  backoff(6);"}, "backoff(5); backoff") ==
        "update backoff in tools");
  CHECK(tools({"-  backoff() backoff", "+  6;"}, "backoff(5); backoff") ==
        "remove backoff from tools");
}

TEST_CASE("a name that one file lost is removed from that file, which the title always says") {
  CHECK(one({Change("cmd/root.go").hunk(1, 1, {"-// RootCmd", "+//"}).over("// RootCmd"),
             Change("cmd/use.go").hunk(1, 1, {"+RootCmd"}).over("RootCmd")}) ==
        "remove RootCmd from root");
  CHECK(one({Change("cmd/root.go").hunk(1, 1, {"-RootCmd", "+rootCmd"}).over("RootCmd")}) ==
        "add rootCmd to root");
}

TEST_CASE(
    "names of two letters, numbers, words of other alphabets and the file's own are left out") {
  CHECK(tools({"+  id() 123 0x f2() tools() Tools()"}, "") == "update tools");
  CHECK(tools({"+  12abc() 0x80 9lives() _ok"}, "") == "add _ok to tools");
  CHECK(tools({"+  \u0436\u0434\u0430\u0442\u044C() caf\u00E9s() \u00E9tude()"}, "") ==
        "update tools");
  CHECK(tools({"+  caf\u00E9s() wait()"}, "") == "add wait to tools");
  CHECK(tools({"+  Zebra()"}, "") == "add Zebra to tools");
  CHECK(tools({"+  \u00C0bcd()"}, "") == "update tools");
  CHECK(tools({"+  up\x7Fwait()"}, "") == "add wait to tools");
  CHECK(tools({"+  \xFF wait()"}, "\xFF") == "add wait to tools");
  const auto parsed = [](const std::string& line) {
    return one({Change("src/parse_args.zig").hunk(1, 1, {line}).over("")});
  };
  CHECK(parsed("+ParseArgs parseArgs parse_args") == "update parse_args");
  CHECK(parsed("+ParseArgs args()") == "add args to parse_args");
}

TEST_CASE(
    "a name in more than one of 16 files of the repository, and in more than two, is common") {
  const auto with = [](std::size_t files, std::size_t holding) {
    std::vector<std::string> texts(holding, "return");
    texts.resize(files);
    return one(
        {Change("src/tools.zig").hunk(1, 1, {"+return(wait(1))"}).over("return wait", texts)});
  };
  CHECK(with(3, 2) == "update return in tools");
  CHECK(with(3, 3) == "update wait in tools");
  CHECK(with(47, 3) == "update wait in tools");
  CHECK(with(48, 3) == "update return in tools");
  CHECK(with(48, 4) == "update wait in tools");
}

TEST_CASE("names are counted in every file of the commit, but taken from the one it names") {
  const ChangedFile main =
      Change("src/tools.zig").hunk(1, 1, {"+retry()", "+wait()", "+x"}).over("wait retry");
  CHECK(one({main}) == "update retry in tools");
  CHECK(one({main, Change("test/cli.zig").hunk(1, 1, {"+wait other", "+other"}).over("other")}) ==
        "update wait in tools");
}

TEST_CASE("a title of more than 72 letters names only the file") {
  const auto with = [](std::size_t letters, const Style& style) {
    return one(
        {Change("src/tools.zig").hunk(1, 1, {"+" + std::string(letters, 'a') + "()"}).over("")},
        style);
  };
  CHECK(with(59, Style{}) == "add " + std::string(59, 'a') + " to tools");
  CHECK(with(60, Style{}) == "update tools");
  const Style typed{.conventional = true};
  CHECK(with(53, typed) == "feat: add " + std::string(53, 'a') + " to tools");
  CHECK(with(54, typed) == "feat: update tools");
}

TEST_CASE(
    "new and deleted files keep their short titles, and a renamed one is named by its lines") {
  CHECK(one({added("src/tools.zig").hunk(0, 1, {"+wait()"}).over("")}) == "add tools");
  CHECK(one({deleted("src/tools.zig").hunk(1, 0, {"-wait()"}).over("wait")}) == "remove tools");
  CHECK(one({Change("src/tools.zig").from("src/old.zig").hunk(1, 1, {"+wait()"}).over("")}) ==
        "add wait to tools");
  CHECK(one({Change("src/mod.zig").hunk(1, 1, {"+wait()"}).over("")}, Style{.capital = true}) ==
        "Add wait to mod");
  CHECK(one({Change("src/mod.zig").hunk(1, 1, {"+wait()"}).over("")},
            Style{.conventional = true, .capital = true}) == "feat: add wait to mod");
  CHECK(one({Change("src/fuzz/mod.zig").hunk(1, 1, {"+fuzz() wait()"}).over("")},
            Style{.folders = {{"mod", {"a", "b", "c", "d"}}}}) == "add wait to fuzz");
}

TEST_CASE("a binary file, a link and a file stored elsewhere are named without their lines") {
  const auto change = [] { return Change("src/tools.zig").hunk(1, 1, {"+wait()"}); };
  CHECK(one({change().over("")}) == "add wait to tools");
  CHECK(one({change().binary(true).over("")}) == "update tools");
  CHECK(one({change().link(true).over("")}) == "update tools");
  CHECK(one({change().whole(true).over("")}) == "update tools");
}

TEST_CASE("a file cut across commits is read as it stands at each of them") {
  const ChangedFile file = Change("src/tools.zig")
                               .hunk(1, 1, {"-old()", "+wait()"})
                               .hunk(9, 9, {"+wait()"})
                               .hunk(19, 19, {"-old()"})
                               .over("old old");
  CHECK(titled({file}, placed({0, 1, 2})) == std::vector<std::string>{"add wait to tools",
                                                                      "update wait in tools",
                                                                      "remove old from tools"});
  CHECK(titled({file}, placed({1, 0, 1})) ==
        std::vector<std::string>{"add wait to tools", "remove old from tools"});
  Plan loose = placed({0, 0, 0});
  loose.spots[1] = {Spot{.held = Held::unplaced}};
  loose.spots[2] = {Spot{.held = Held::left_out}};
  CHECK(titled({file}, loose) == std::vector<std::string>{"add wait to tools"});
  Plan lines = placed({0, 1, 1});
  lines.spots[0] = {Spot{.held = Held::commit, .commit = 1}, Spot{.held = Held::commit}};
  CHECK(titled({file}, lines) ==
        std::vector<std::string>{"add wait to tools", "remove old from tools"});
}
}
