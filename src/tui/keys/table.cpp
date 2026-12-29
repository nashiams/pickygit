#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <string_view>

#include "tui/tui.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
constexpr std::array anywhere{Panel::status, Panel::files, Panel::plan, Panel::commits,
                              Panel::patch};
constexpr std::array on_plan{Panel::plan};
constexpr std::array on_patch{Panel::patch};
constexpr std::array on_files_plan{Panel::files, Panel::plan};
constexpr std::array on_files_patch{Panel::files, Panel::patch};
constexpr std::array on_plan_patch{Panel::plan, Panel::patch};
constexpr std::array on_files_plan_patch{Panel::files, Panel::plan, Panel::patch};
constexpr std::array on_files_plan_commits{Panel::files, Panel::plan, Panel::commits};
struct Key {
  std::string_view key{};
  std::string_view label{};
  std::span<const Panel> where{};
};
constexpr std::array keys{
    Key{"tab", "go to the next panel", anywhere},
    Key{"enter", "go in", on_files_plan},
    Key{"esc", "back", on_patch},
    Key{"x", "reviewed", on_plan_patch},
    Key{"space", "select a hunk or line", on_files_patch},
    Key{"a", "hunks or single lines", on_patch},
    Key{"ctrl+p", "patch options", on_files_patch},
    Key{"d", "leave out", on_files_plan_patch},
    Key{"s", "squash", on_plan},
    Key{"f", "squash, keeping the lower title", on_plan},
    Key{"ctrl+j", "move the commit down", on_plan},
    Key{"ctrl+k", "move the commit up", on_plan},
    Key{"r", "reword here", on_plan},
    Key{"R", "reword in your editor", on_plan},
    Key{"c", "comment", on_plan_patch},
    Key{"e", "open the file at this line in your editor", on_files_patch},
    Key{"h", "previous hunk", on_patch},
    Key{"l", "next hunk", on_patch},
    Key{"n", "next file", on_patch},
    Key{"N", "previous file", on_patch},
    Key{"W", "side by side", on_patch},
    Key{"{", "less context", on_patch},
    Key{"}", "more context", on_patch},
    Key{"ctrl+w", "hide whitespace changes", on_patch},
    Key{"/", "search", on_files_plan_commits},
    Key{"ctrl+s", "filter: unreviewed, flagged, changes existing code", on_plan},
    Key{"+", "bigger screen", anywhere},
    Key{"_", "smaller screen", anywhere},
    Key{"z", "undo", anywhere},
    Key{"Z", "redo", anywhere},
    Key{"q", "quit and keep your place", anywhere},
};
}
}

Menu key_list(Panel focus) {
  Menu menu{.title = "Keys"};
  for (const tui_detail::Key& key : tui_detail::keys) {
    if (std::ranges::contains(key.where, focus)) {
      menu.choices.push_back({std::string(key.key), std::string(key.label)});
    }
  }
  return menu;
}
}
