#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
constexpr std::string_view edge = "│";
constexpr std::size_t list_start = edge.size() + 47;

State opened_with(const Popup& popup) {
  State state{};
  state.view = View::full;
  state.popup = popup;
  return state;
}

std::vector<std::string> listed(Panel focus) {
  std::vector<std::string> out{};
  for (const std::string& row : rows_of(render(opened_with(key_list(focus)), {160, 45}))) {
    if (row.find(edge, list_start) == list_start) {
      const std::string text = row.substr(list_start + edge.size());
      const std::string inside = text.substr(0, text.find(edge));
      out.push_back(inside.substr(0, inside.find_last_not_of(' ') + 1));
    }
  }
  return out;
}
}

TEST_CASE("? lists every key that works in the panel, and nothing else") {
  using Rows = std::vector<std::string>;
  CHECK(listed(Panel::status) == Rows{"tab  go to the next panel", "+    bigger screen",
                                      "_    smaller screen",
                                      "m    apply: write the planned commits", "z    undo",
                                      "Z    redo", "q    quit and keep your place"});
  CHECK(listed(Panel::commits) == Rows{"tab  go to the next panel", "/    search",
                                       "+    bigger screen", "_    smaller screen",
                                       "m    apply: write the planned commits", "z    undo",
                                       "Z    redo", "q    quit and keep your place"});
  CHECK(listed(Panel::files) ==
        Rows{"tab     go to the next panel", "enter   go in", "space   select a hunk or line",
             "ctrl+p  patch options", "d       leave out",
             "e       open the file at this line in your editor", "/       search",
             "+       bigger screen", "_       smaller screen",
             "m       apply: write the planned commits", "z       undo", "Z       redo",
             "q       quit and keep your place"});
  CHECK(listed(Panel::patch) == Rows{"tab     go to the next panel",
                                     "esc     back",
                                     "x       reviewed",
                                     "space   select a hunk or line",
                                     "a       hunks or single lines",
                                     "ctrl+p  patch options",
                                     "d       leave out",
                                     "c       comment",
                                     "e       open the file at this line in your editor",
                                     "h       previous hunk",
                                     "l       next hunk",
                                     "n       next file",
                                     "N       previous file",
                                     "W       side by side",
                                     "{       less context",
                                     "}       more context",
                                     "ctrl+w  hide whitespace changes",
                                     "+       bigger screen",
                                     "_       smaller screen",
                                     "m       apply: write the planned commits",
                                     "z       undo",
                                     "Z       redo",
                                     "q       quit and keep your place"});
}

TEST_CASE("a list longer than the window scrolls and leaves the screen's edge in view") {
  Menu menu = key_list(Panel::patch);
  menu.at = 12;
  const std::vector<std::string> rows = rows_of(render(opened_with(menu), {60, 16}));
  CHECK(rows ==
        std::vector<std::string>{"╭─Patch────────────────────────────────────────────────────╮",
                                 "│                                                          │",
                                 "│ ╭─Keys─────────────────────────────────────────────────╮ │",
                                 "│ │c       comment                                       │ │",
                                 "│ │e       open the file at this line in your editor     │ │",
                                 "│ │h       previous hunk                                 │ │",
                                 "│ │l       next hunk                                     │ │",
                                 "│ │n       next file                                     │ │",
                                 "│ │N       previous file                                 │ │",
                                 "│ │W       side by side                                  │ │",
                                 "│ │{       less context                                  │ │",
                                 "│ │}       more context                                  │ │",
                                 "│ │ctrl+w  hide whitespace changes                       │ │",
                                 "╰─╰─────────────────────────────────────────────13 of 23─╯─╯", "",
                                 "Execute: enter | Close: esc"});
}

TEST_CASE("a title as wide as its box fits, and a longer one is cut before the corner") {
  const auto top = [](const std::string& title) {
    return rows_of(render(opened_with(Prompt{.title = title, .text = "why?"}), {60, 16}))[6];
  };
  CHECK(top("Comment on src/middleware/language/language.test.ts:4") ==
        "│ ╭─Comment on src/middleware/language/language.test.ts:4╮ │");
  CHECK(top("Comment on src/middleware/language/language.test.ts:42") ==
        "│ ╭─Comment on src/middleware/language/language.test.ts:…╮ │");
}

TEST_CASE("a box over wide characters keeps the edges of every row in place") {
  State state = opened_with(Prompt{.title = "Comment", .text = "why?"});
  const std::string wide = times("漢", 38);
  const std::string even = "+" + wide;
  const std::string odd = "+a" + wide;
  state.files = {
      made_up("wide.txt", {even, odd, even, odd, even, odd, even, odd, even, odd, even, odd})};
  const std::vector<std::string> rows = rows_of(render(state, {80, 24}));
  CHECK(rows[9] == "│+" + wide + " │");
  CHECK(rows[10] ==
        "│+a漢漢 ╭─Comment──────────────────────────────────────────────────────╮ 漢漢漢│");
  CHECK(rows[11] == "│+漢漢漢" + boxed("why?▏") + "漢漢漢 │");
  CHECK(rows[12] ==
        "│+a漢漢 ╰──────────────────────────────────────────────────────────────╯ 漢漢漢│");
  CHECK(rows[13] == "│+" + wide + " │");
}

TEST_CASE("a box cuts a wide letter together with the mark on it") {
  for (const std::string& letter : {"漢" + utf8(0x301), "⚡" + utf8(0xfe0f), "か" + utf8(0x3099)}) {
    State state = opened_with(Prompt{.title = "Comment", .text = "why?"});
    state.files = {made_up("wide.txt", std::vector<std::string>(12, "+a" + times(letter, 38)))};
    const std::vector<std::string> rows = rows_of(render(state, {80, 24}));
    const std::string left = "│+a" + times(letter, 2) + " ";
    const std::string right = " " + times(letter, 3) + "│";
    CHECK(rows[10] == left + "╭─Comment" + times("─", 54) + "╮" + right);
    CHECK(rows[11] == left + boxed("why?▏") + right);
    CHECK(rows[12] == left + "╰" + times("─", 62) + "╯" + right);
  }
}
}
