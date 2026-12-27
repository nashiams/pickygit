#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "frame/frame.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
constexpr std::size_t widest = 64;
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

Area centred(Canvas& canvas, std::size_t rows) {
  const std::size_t width = std::min(canvas.size.width - 4, widest);
  const std::size_t height = std::min(rows + 2, canvas.size.height - 4);
  const Area area{(canvas.size.width - width) / 2, (canvas.size.height - height) / 2, width,
                  height};
  for (std::size_t top = area.top; top < area.top + area.height; ++top) {
    put(canvas, area.left, top, Line(area.width, Cell{}));
  }
  return area;
}

void shown(Canvas&, const std::monostate&) {}

void shown(Canvas& canvas, const Menu& menu) {
  const Area inner = framed(canvas, centred(canvas, menu.choices.size()), menu.title,
                            position(menu.at, menu.choices.size()), true);
  std::size_t keyed{};
  for (const Choice& choice : menu.choices) {
    keyed = std::max(keyed, choice.key.size());
  }
  listed(canvas, inner, menu.choices.size(), menu.at, true, [&](std::size_t line) {
    const Choice& choice = menu.choices[line];
    return Row{{{choice.key, Look::hunk},
                {std::string(keyed + 2 - choice.key.size(), ' '), Look::plain},
                {choice.label, Look::plain}},
               {}};
  });
}

void shown(Canvas& canvas, const Prompt& prompt) {
  const Area inner = framed(canvas, centred(canvas, 1), prompt.title, {}, true);
  const std::vector<Line> lines = wrapped({{prompt.text, Look::plain}}, inner.width - 1, none);
  put(canvas, inner.left, inner.top, lines.back());
  put(canvas, inner.left + lines.back().size(), inner.top, {{"▏", Look::good}});
}
}

void popup(Canvas& canvas, const State& state) {
  std::visit([&canvas](const auto& open) { shown(canvas, open); }, state.popup);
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
