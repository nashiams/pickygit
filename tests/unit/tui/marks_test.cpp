#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/edit/edit.hpp"
#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "hono.hpp"
#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
constexpr std::size_t plan_panel = 2;
constexpr std::size_t files_panel = 1;

Plan marked() {
  const std::vector<ChangedFile>& files = hono().session.changes().files;
  const Plan& planned = hono().session.saved().plan;
  const std::vector<Facts> noted =
      facts(files, holdings(files, slots_of(files), planned), links_of(files));
  const auto importer =
      std::ranges::find_if(noted, [](const Facts& one) { return !one.imports.empty(); });
  REQUIRE(importer != noted.end());
  const auto at = static_cast<std::uint32_t>(importer - noted.begin());
  std::vector<Edit> edits{
      MarkReviewed{.commit = 0, .reviewed = true}, MarkReviewed{.commit = 1, .reviewed = true},
      SetNote{.commit = at, .note = "the router change is what this is for"},
      AddComment{.commit = at, .comment = {.text = "check the trailing slash case"}},
      AddComment{.commit = at, .comment = {.text = "keep the old name as an alias"}}};
  for (std::uint32_t lower = importer->imports.front(); lower + 1 < planned.commits.size();
       ++lower) {
    edits.emplace_back(Swap{.lower = lower});
  }
  return replayed(slots_of(files), planned, edits);
}
}

TEST_CASE("the files panel draws the tree with each file's commits") {
  State state = screen_of(hono().session.saved().plan, View::normal);
  state.focus = Panel::files;
  state.at[files_panel] = 4;
  CHECK(approved("files", state));
}

TEST_CASE("reviewed marks, a problem, a note and comments show on the plan") {
  State state = screen_of(marked(), View::normal);
  const auto red =
      std::ranges::find_if(state.plan, [](const PlanRow& row) { return !row.problem.empty(); });
  REQUIRE(red != state.plan.end());
  state.at[plan_panel] = static_cast<std::size_t>(red - state.plan.begin());
  state.message = "✓ #2 reviewed · next that changes existing code: #3 · undo: z";
  CHECK(approved("marked", state));
}
}
