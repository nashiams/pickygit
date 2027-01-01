#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/note/facts.hpp"
#include "keys/keys.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
constexpr auto working = std::to_array<std::string_view>(
    {"checking the titles", "putting the commits together", "building each commit"});
}

ApplyPopup apply_popup(const State& state) {
  ApplyPopup popup{.all = state.plan.size()};
  for (std::size_t at = 0; at < state.plan.size(); ++at) {
    if (!state.plan[at].problem.empty()) {
      popup.problems.push_back({.what = numbered(at) + " " + state.plan[at].problem});
    }
  }
  for (const FileRow& row : state.tree) {
    if (row.unplaced) {
      popup.problems.push_back({.what = state.files[row.file].new_path +
                                        " has lines in no commit · place them: ctrl+p in [2]"});
    }
  }
  popup.stage = popup.problems.empty() ? ApplyStage::titles : ApplyStage::ready;
  return popup;
}

Menu apply_list(const State& state, const ApplyPopup& now) {
  const bool fine = now.problems.empty();
  const std::string commits = many(now.all, "commit");
  const std::string branch = state.branch.empty() ? "a detached HEAD" : state.branch;
  Menu list{.title = "Apply plan"};
  std::vector<Choice>& rows = list.choices;
  rows.push_back({"", fine ? "Writes " + commits + " on " + branch
                           : "Nothing can be written. Fix these, then press m again:"});
  for (const std::string& warning : now.warnings) {
    rows.push_back({"!", warning});
  }
  for (const ApplyProblem& problem : now.problems) {
    rows.push_back({"✗", problem.what});
    for (const std::string& line : problem.lines) {
      rows.push_back({" ", line});
    }
  }
  if (now.stage < ApplyStage::ready) {
    rows.push_back({"…", std::string(working[nth(now.stage)]) + ": " + std::to_string(now.done) +
                             " of " + std::to_string(now.all) +
                             (now.stage == ApplyStage::builds ? " · " + now.command : "")});
  } else if (fine && !now.command.empty()) {
    rows.push_back({"✓", "build and tests pass on " + std::to_string(now.all) + " of " + commits});
  }
  rows.emplace_back();
  if (fine) {
    rows.push_back(
        {"", "Apply " + commits + (now.stage < ApplyStage::ready ? " · not ready yet" : "")});
  }
  rows.push_back({"", "Cancel"});
  const std::size_t last = rows.size() - 1;
  list.at = std::min(now.row.value_or(fine ? last - 1 : last), last);
  return list;
}

void decide(Turn& turn, ApplyPopup popup, std::string_view key) {
  const Menu list = apply_list(turn.state, popup);
  const std::size_t last = list.choices.size() - 1;
  const std::size_t button = popup.problems.empty() ? last - 1 : last;
  const bool writes =
      key == "enter" && list.at == button && button < last && popup.stage == ApplyStage::ready;
  if (writes || key == "esc" || (key == "enter" && list.at == last)) {
    turn.state.popup = std::monostate{};
    turn.state.message =
        writes ? "writing " + many(popup.all, "commit") + "…" : "nothing was written";
    turn.action = writes ? Action{WriteCommits{popup.signs}} : Action{CancelApply{}};
    return;
  }
  if (key == "j" || key == "k") {
    const std::size_t to = moved(list.at, last + 1, key == "j");
    popup.row = to == button ? std::nullopt : std::optional(to == last ? none : to);
  }
  turn.state.popup = std::move(popup);
}
}

bool at_work(const State& state) {
  return std::holds_alternative<ApplyPopup>(state.popup) &&
         std::get<ApplyPopup>(state.popup).stage < ApplyStage::ready;
}

std::string written_words(std::size_t commits, std::string_view backup) {
  return many(commits, "commit") + " written" +
         (backup.empty() ? "" : " · before: " + std::string(backup));
}
}
