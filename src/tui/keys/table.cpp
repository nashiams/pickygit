#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "keys/keys.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
constexpr std::string_view moments = "1234p*?";
constexpr std::size_t picked = 5;
constexpr std::size_t asked = 6;
constexpr std::string_view anywhere = "1234p";
struct Key {
  std::string_view key{};
  std::string_view label{};
  std::string_view where{};
};
constexpr std::array keys{
    Key{"1", "", anywhere},
    Key{"2", "", anywhere},
    Key{"3", "", anywhere},
    Key{"4", "", anywhere},
    Key{"j", "", "-234p"},
    Key{"k", "", "-234p"},
    Key{"esc", "", "-2"},
    Key{"?", "", anywhere},
    Key{"tab", "go to the next panel", anywhere},
    Key{"enter", "go in", "-23"},
    Key{"esc", "back", "----p"},
    Key{"x", "reviewed", "--3-p"},
    Key{"space", "select a hunk or line", "-2--p"},
    Key{"a", "hunks or single lines", "----p"},
    Key{"ctrl+p", "patch options", "-2--p"},
    Key{"d", "leave out", "-23-p"},
    Key{"s", "squash", "--3"},
    Key{"f", "squash, keeping the lower title", "--3"},
    Key{"ctrl+j", "move the commit down", "--3"},
    Key{"ctrl+k", "move the commit up", "--3"},
    Key{"r", "reword here", "--3"},
    Key{"R", "reword in your editor", "--3"},
    Key{"c", "comment", "--3-p"},
    Key{"e", "open the file at this line in your editor", "-2--p"},
    Key{"h", "previous hunk", "----p"},
    Key{"l", "next hunk", "----p"},
    Key{"n", "next file", "----p"},
    Key{"N", "previous file", "----p"},
    Key{"W", "side by side", "----p"},
    Key{"{", "less context", "----p"},
    Key{"}", "more context", "----p"},
    Key{"ctrl+w", "hide whitespace changes", "----p"},
    Key{"/", "search", "-234"},
    Key{"ctrl+s", "filter: unreviewed, flagged, changes existing code", "--3"},
    Key{"+", "bigger screen", anywhere},
    Key{"_", "smaller screen", anywhere},
    Key{"m", "apply: write the planned commits", anywhere},
    Key{"z", "undo", anywhere},
    Key{"Z", "redo", anywhere},
    Key{"q", "quit and keep your place", anywhere},
};
struct Word {
  std::string_view when{};
  std::string_view key{};
  std::string_view words{};
  std::string_view brief{};
};
constexpr std::array bar_words{
    Word{"1--4", "3", "Go to the plan", "Plan"},
    Word{"-2", "enter", "See its hunks", "Open"},
    Word{"--3", "x", "Looks right", "Reviewed"},
    Word{"--3", "enter", "Hunk in the wrong place", "Open"},
    Word{"--3", "c", "Comment", "Comment"},
    Word{"----p", "l", "Next change", "Next"},
    Word{"-2--p", "space", "This one's misplaced", "Select"},
    Word{"----p", "esc", "Back", "Back"},
    Word{"1234", "m", "Apply", "Apply"},
    Word{"1234", "?", "All", "All"},
    Word{"-----*", "ctrl+p", "Move it", "Move"},
    Word{"-----*", "d", "Leave it out", "Leave out"},
    Word{"-----*", "esc", "Cancel", "Cancel"},
    Word{"------?", "enter", "Execute", "Execute"},
    Word{"------?", "esc", "Close", "Close"},
};

bool fits(std::string_view when, std::size_t now) { return when.find(moments[now]) == now; }
}

bool works(std::string_view key, Panel focus) {
  return std::ranges::any_of(
      keys, [&](const Key& row) { return row.key == key && fits(row.where, nth(focus)); });
}

std::vector<Choice> offers(const State& state) {
  const bool chosen = !state.selected.empty() && works("space", state.focus);
  const bool open = !std::holds_alternative<std::monostate>(state.popup);
  const std::size_t now = open ? asked : chosen ? picked : nth(state.focus);
  std::vector<Choice> shown{};
  for (const Word& word : bar_words) {
    if (fits(word.when, now)) {
      const auto used = state.uses.find(std::string(word.key));
      const bool known = used != state.uses.end() && used->second >= learned;
      shown.push_back({std::string(word.key), std::string(known ? word.brief : word.words)});
    }
  }
  return shown;
}
}

Menu key_list(Panel focus) {
  Menu menu{.title = "Keys", .key = "?"};
  for (const tui_detail::Key& key : tui_detail::keys) {
    if (!key.label.empty() && tui_detail::fits(key.where, tui_detail::nth(focus))) {
      menu.choices.push_back({std::string(key.key), std::string(key.label)});
    }
  }
  return menu;
}
}
