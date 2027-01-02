#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/group/group.hpp"
#include "core/names/written.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
std::vector<Written> many(int files, const std::string& before, const std::string& after,
                          const std::string& text) {
  std::vector<Written> change;
  for (int at = 0; at < files; ++at) {
    change.push_back(created(before + std::to_string(at) + after, text));
  }
  return change;
}

std::size_t waits_for(const std::string& text, std::vector<Written> change,
                      const Sample& sample = {}) {
  change.push_back(rewritten("user.txt", "", text + "\n"));
  return waits_in(change, sample).size();
}
}

TEST_CASE("a name that more than thirty-two changed files go by names none of them") {
  CHECK(waits_for("see part", many(32, "in", "/part.ts", "")) == 32);
  CHECK(waits_for("see part", many(33, "in", "/part.ts", "")) == 0);
  Sample sample = sampled(1, 0, "");
  sample.paths[0] = "docs/index.md";
  CHECK(waits_for("see web", many(32, "in", "/web/index.ts", ""), sample) == 32);
  CHECK(waits_for("see web", many(33, "in", "/web/index.ts", ""), sample) == 0);
}

TEST_CASE("a folder of more than thirty-two changed files names none of them") {
  CHECK(waits_for("lib.render()", many(32, "lib/m", ".go", "render\n")) == 32);
  CHECK(waits_for("lib.render()", many(33, "lib/m", ".go", "render\n")) == 0);
}

TEST_CASE("the files of one side alone make a name crowded") {
  std::vector<Written> change{created("new/part.ts", "")};
  for (int at = 0; at < 33; ++at) {
    change.push_back(erased("old" + std::to_string(at) + "/part.ts", ""));
  }
  CHECK(waits_for("see part", change) == 1);
}

TEST_CASE("a path that more than 256 changed files end in names none of them") {
  CHECK(waits_for("see part.ts", many(256, "in", "/part.ts", "")) == 256);
  CHECK(waits_for("see part.ts", many(257, "in", "/part.ts", "")) == 0);
  CHECK(waits_for("see in7/part.ts", many(257, "in", "/part.ts", "")) == 1);
  CHECK(waits_for("see deep/part", many(256, "in", "/deep/part", "")) == 256);
  CHECK(waits_for("see deep/part", many(257, "in", "/deep/part", "")) == 0);
  CHECK(waits_for("see lib/part", many(256, "lib/part.e", "", "")) == 256);
  CHECK(waits_for("see lib/part", many(257, "lib/part.e", "", "")) == 0);
}

TEST_CASE("a word that more than 256 files gain ties nothing") {
  const auto change = [](int files) {
    std::vector<Written> made;
    for (int at = 0; at < files; ++at) {
      made.push_back(rewritten("lib/m" + std::to_string(at) + ".go", "", "render\n"));
    }
    return made;
  };
  CHECK(waits_for("m7.render()", change(255)) == 1);
  CHECK(waits_for("m7.render()", change(256)) == 0);
}

TEST_CASE("the words of a large change tie nothing, and its path still does") {
  const auto ties = [](bool large_main, bool large_util, bool new_util) {
    std::vector<Written> change{rewritten("main.js", "", "see util\nrender()\n"),
                                rewritten("util.js", "", "function render() {}\n")};
    change[0].file.large(large_main);
    change[1].file.large(large_util).old_mode(new_util ? "" : "100644");
    return waits_in(change) == Shown{"main.js > util.js"};
  };
  CHECK(ties(false, false, false));
  CHECK_FALSE(ties(true, false, false));
  CHECK_FALSE(ties(false, true, false));
  CHECK(ties(false, true, true));
}

TEST_CASE("a text over four megabytes names nothing but on its changed lines") {
  const std::string limit(std::size_t{1} << 22, ' ');
  const auto main = [](const std::string& before) {
    Written file = rewritten("main.js", "", "render()\n");
    file.before = before;
    file.after = "see util\nrender()\n";
    return file;
  };
  const Written util = rewritten("util.js", "", "function render() {}\n");
  CHECK(waits_in({main(limit), util}) == Shown{"main.js > util.js"});
  CHECK(waits_in({main(limit + " "), util}) == Shown{});
  CHECK(waits_in({main(limit + " "), created("render.js", "")}) == Shown{"main.js > render.js"});
}

TEST_CASE("the folders of a path more than thirty-two deep name nothing") {
  const Written main = rewritten("main.txt", "", "top.render()\n");
  const std::string shallow = "top/" + times("d/", 31) + "leaf.txt";
  const std::string deep = "top/" + times("d/", 32) + "leaf.txt";
  CHECK(waits_in({main, rewritten(shallow, "", "render\n")}) == Shown{"main.txt > " + shallow});
  CHECK(waits_in({main, rewritten(deep, "", "render\n")}) == Shown{});
  CHECK(waits_in({rewritten("main.txt", "", deep + "\n"), created(deep, "")}) ==
        Shown{"main.txt > " + deep});
  const Written by_end = rewritten("main.txt", "", "d/leaf.txt\n");
  const Sample sample = sampled(32, 32, "leaf");
  CHECK(waits_in({by_end, created(shallow, "")}, sample) == Shown{"main.txt > " + shallow});
  CHECK(waits_in({by_end, created(deep, "")}, sample) == Shown{});
}

TEST_CASE("a change of many files in two folders whose names stand in every file gets its plan" *
          doctest::test_suite("heavy")) {
  std::vector<Written> change;
  for (int at = 0; at < 20000; ++at) {
    const std::string number = std::to_string(at);
    change.push_back(rewritten((at % 2 == 0 ? "left/f" : "right/f") + number + ".zig", "",
                               "left right only" + number + "\n"));
  }
  const std::vector<ChangedFile> files = files_of(change);
  const Links links = links_in(change, {});
  CHECK(std::ranges::all_of(links.waits | std::views::join,
                            [](const auto& waits) { return waits.empty(); }));
  CHECK(plan(files, changed_words(files, {}), links).spots.size() == files.size());
}
}
