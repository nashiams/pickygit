#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <numeric>
#include <string>
#include <vector>

#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
constexpr Size widest{160, 45};

std::chrono::nanoseconds best_time(const State& state) {
  std::chrono::nanoseconds best = std::chrono::nanoseconds::max();
  for (int run = 0; run < 5; ++run) {
    const auto start = std::chrono::steady_clock::now();
    const std::string text = render(state, widest);
    best = std::min(best, std::chrono::duration_cast<std::chrono::nanoseconds>(
                              std::chrono::steady_clock::now() - start));
    CHECK(text.size() > widest.height);
  }
  return best;
}

FileDiff file_of(std::size_t lines) {
  std::vector<std::string> body{};
  for (std::size_t line = 0; line < lines; ++line) {
    body.push_back((line % 3 == 0 ? "-old line " : "+new line ") + std::to_string(line));
  }
  return made_up("open.txt", body);
}

State change_of(std::size_t files, std::size_t lines) {
  State state{std::vector<FileDiff>(files, made_up("other.txt", {"+other"})), files / 2,
              View::full};
  state.files[state.open] = file_of(lines);
  return state;
}

State plan_of(std::size_t commits) {
  State state = change_of(10, 400);
  state.view = View::normal;
  state.plan.assign(commits, PlanRow{.title = "feat(router): add a route", .lines = 120});
  state.listed.resize(commits);
  std::iota(state.listed.begin(), state.listed.end(), 0U);
  state.tree.assign(commits, FileRow{.name = "a.ts", .change = 'M', .commits = {0, 1}});
  state.log.assign(commits, LogRow{.id = "1543b823", .subject = "fix(router): keep the slash"});
  state.at = {0, commits / 2, commits / 2, commits / 2, 0};
  return state;
}
}

TEST_CASE("drawing costs the window and the open file, never the whole change" *
          doctest::test_suite("heavy")) {
  const auto few = best_time(change_of(1000, 4000));
  const auto many = best_time(change_of(16000, 4000));
  CHECK(many < few * 4);
  const auto small = best_time(change_of(10, 4000));
  const auto large = best_time(change_of(10, 16000));
  CHECK(large < small * 8);
}

TEST_CASE("drawing the panels costs the window, never the whole plan" *
          doctest::test_suite("heavy")) {
  const auto few = best_time(plan_of(1000));
  const auto many = best_time(plan_of(64000));
  CHECK(many < few * 4);
}
}
