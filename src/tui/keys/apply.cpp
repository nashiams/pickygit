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

ApplyPopup apply_popup(const State& state) { return {.all = state.plan.size()}; }

Menu apply_list(const State& state, const ApplyPopup& now) {
  const std::string commits = many(now.all, "commit");
  const std::string branch = state.branch.empty() ? "a detached HEAD" : state.branch;
  Menu list{.title = "Apply plan"};
  std::vector<Choice>& rows = list.choices;
  rows.push_back({"", "Writes " + commits + " on " + branch});
  for (const std::string& warning : now.warnings) {
    rows.push_back({"!", warning});
  }
  if (now.stage < ApplyStage::ready) {
    rows.push_back({"…", std::string(working[nth(now.stage)]) + ": " + std::to_string(now.done) +
                             " of " + std::to_string(now.all) +
                             (now.stage == ApplyStage::builds ? " · " + now.command : "")});
  } else if (!now.command.empty()) {
    rows.push_back({"✓", "build and tests pass on " + std::to_string(now.all) + " of " + commits});
  }
  rows.emplace_back();
  rows.push_back(
      {"", "Apply " + commits + (now.stage < ApplyStage::ready ? " · not ready yet" : "")});
  rows.push_back({"", "Cancel"});
  const std::size_t last = rows.size() - 1;
  list.at = std::min(now.row.value_or(last - 1), last);
  return list;
}

void decide(Turn& turn, ApplyPopup popup, std::string_view key) {
  const Menu list = apply_list(turn.state, popup);
  const std::size_t last = list.choices.size() - 1;
  const bool writes = key == "enter" && list.at == last - 1 && popup.stage == ApplyStage::ready;
  if (writes || key == "esc" || (key == "enter" && list.at == last)) {
    turn.state.popup = std::monostate{};
    turn.state.message =
        writes ? "writing " + many(popup.all, "commit") + "…" : "nothing was written";
    turn.action = writes ? Action{WriteCommits{popup.signs}} : Action{CancelApply{}};
    return;
  }
  if (key == "j" || key == "k") {
    const std::size_t to = moved(list.at, last + 1, key == "j");
    popup.row = to == last - 1 ? std::nullopt : std::optional(to == last ? none : to);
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
