#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "keys/keys.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit {
namespace tui_detail {
Menu menu_of(std::string_view title, const std::vector<std::string>& labels, std::string_view key) {
  Menu menu{.title = std::string(title), .key = std::string(key)};
  for (const std::string& label : labels) {
    menu.choices.push_back({"", label});
  }
  return menu;
}
namespace {
constexpr std::size_t panels = 4;
constexpr std::size_t views = 3;

std::size_t moved(std::size_t at, std::size_t count, bool on) {
  return on ? at + (at + 1 < count ? 1 : 0) : at - (at > 0 ? 1 : 0);
}

std::size_t rows_in(const State& state) {
  const std::array counts{std::size_t{}, state.tree.size(), state.listed.size(), state.log.size()};
  return counts[nth(state.focus)];
}

std::size_t row_at(const State& state) {
  const std::size_t at = state.at[nth(state.focus)];
  return state.focus == Panel::plan ? state.listed.size() - 1 - position_of(state, at) : at;
}

void go_to(State& state, std::size_t row) {
  if (row >= rows_in(state)) {
    return;
  }
  if (state.focus == Panel::plan) {
    show_commit(state, state.listed[state.listed.size() - 1 - row]);
    return;
  }
  state.at[nth(state.focus)] = row;
  if (state.focus == Panel::files) {
    const auto from = state.tree.begin() + static_cast<std::ptrdiff_t>(row);
    land(state, std::ranges::find(from, state.tree.end(), false, &FileRow::folder)->file);
  }
}

std::string where_words(const State& state) {
  const std::vector<std::uint32_t> hunks = scope(state);
  const auto changing = std::ranges::count_if(hunks, [&state](std::uint32_t at) {
    return std::ranges::any_of(marks_in(state, at), [&](const Mark& mark) {
      return state.slots[at].signs.substr(mark.line, 1) == "-";
    });
  });
  const auto here = std::ranges::lower_bound(hunks, slot_here(state)) - hunks.begin();
  return "hunk " + std::to_string(here + 1) + " of " + std::to_string(hunks.size()) + " · " +
         std::to_string(changing) + " of them " + (changing == 1 ? "changes" : "change") +
         " existing lines";
}

void focus_on(State& state, Panel panel) {
  state.focus = panel;
  if (panel == Panel::files || panel == Panel::plan) {
    state.from = panel;
    go_to(state, row_at(state));
  }
}

auto next_to(const auto& all, const auto& is_here, bool on) {
  const auto here = std::ranges::find_if(all, is_here) - all.begin();
  return all[moved(static_cast<std::size_t>(here), all.size(), on)];
}

void step_line(State& state, bool down) {
  const std::vector<PatchRow> rows = stops(state);
  if (!rows.empty()) {
    const PatchRow to =
        next_to(rows, [&](const PatchRow& row) { return at_cursor(state, row); }, down);
    state.hunk = to.hunk;
    state.at[nth(Panel::patch)] = to.one;
  }
}

void step_hunk(State& state, bool on) {
  const std::uint32_t here = slot_here(state);
  std::vector<std::uint32_t> slots = scope(state);
  std::erase_if(slots, [&](std::uint32_t slot) { return on ? slot <= here : slot >= here; });
  std::ranges::sort(slots, {}, [&](std::uint32_t slot) { return on ? slot : here - slot; });
  const auto next = std::ranges::find_if(
      slots, [&state](std::uint32_t slot) { return shows_change(state, slot); });
  const Slot& to = state.slots[next == slots.end() ? here : *next];
  land(state, to.file, to.hunk);
  state.message = where_words(state);
}

void step_file(State& state, bool on) {
  std::vector<std::uint32_t> files{};
  if (const std::optional<Spot> shown = viewed(state)) {
    files = state.plan[shown->commit].files;
  } else {
    const auto rows = std::views::filter([](const FileRow& row) { return !row.folder; });
    std::ranges::transform(state.tree | rows, std::back_inserter(files), &FileRow::file);
  }
  land(state, next_to(files, [&state](std::uint32_t file) { return file == state.open; }, on));
  state.message = where_words(state);
  state.at[nth(Panel::files)] = tree_row(state, state.open);
}

char folded(char letter) {
  return static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
}

std::string row_text(const State& state, std::size_t row) {
  if (state.focus == Panel::plan) {
    const std::size_t commit = state.listed[state.listed.size() - 1 - row];
    return numbered(commit) + " " + state.plan[commit].title;
  }
  if (state.focus == Panel::commits) {
    return state.log[row].id + " " + state.log[row].subject;
  }
  return state.tree[row].folder ? std::string() : state.files[state.tree[row].file].new_path;
}

void change_context(Turn& turn, bool more) {
  State& state = turn.state;
  if (state.text.empty()) {
    state.context = std::min(state.context, git_context);
    if (more && state.context == git_context) {
      turn.action = ReadText{state.open};
    }
  }
  state.context = more ? state.context + 1 : state.context - (state.context > 0 ? 1 : 0);
  state.message = many(state.context, "line") + " of context";
}

void find_next(State& state, const std::string& text) {
  state.search = text;
  std::vector<std::size_t> found{};
  for (std::size_t row = 0; row < rows_in(state); ++row) {
    const std::string shown = row_text(state, row);
    if (!std::ranges::search(shown, text, {}, folded, folded).empty()) {
      found.push_back(row);
    }
  }
  if (found.empty()) {
    state.message = "nothing here matches " + text;
    return;
  }
  const auto after = std::ranges::upper_bound(found, row_at(state));
  const auto next = after == found.end() ? found.begin() : after;
  go_to(state, *next);
  state.message = "match " + std::to_string(next - found.begin() + 1) + " of " +
                  std::to_string(found.size()) + " · next match: / then enter";
}

bool go(State& state, std::string_view key) {
  if ((key == "j" || key == "k") && state.focus == Panel::patch) {
    step_line(state, key == "j");
  } else if (key == "j" || key == "k") {
    go_to(state, moved(row_at(state), rows_in(state), key == "j"));
  } else if (key == "enter" && !state.slots.empty()) {
    state.focus = Panel::patch;
    state.message = where_words(state);
  } else if (key == "h" || key == "l") {
    step_hunk(state, key == "l");
  } else if (key == "n" || key == "N") {
    step_file(state, key == "n");
  } else if (key == "esc" && !state.selected.empty()) {
    state.selected.clear();
  } else if (key == "esc") {
    state.focus = state.from;
  } else if (key == "tab") {
    focus_on(state, static_cast<Panel>((nth(state.focus) + 1) % panels));
  } else if (key >= "1" && key <= "4") {
    focus_on(state, static_cast<Panel>(key[0] - '1'));
  } else {
    return false;
  }
  return true;
}

bool look(Turn& turn, std::string_view key) {
  State& state = turn.state;
  if (key == "+" || key == "_") {
    state.view = static_cast<View>((nth(state.view) + (key == "+" ? 1 : views - 1)) % views);
    state.flipped = false;
  } else if (key == "W") {
    state.flipped = !state.flipped;
  } else if (key == "{" || key == "}") {
    change_context(turn, key == "}");
    settle(state);
  } else if (key == "ctrl+w") {
    state.loose = !state.loose;
    state.message = state.loose ? "whitespace changes hidden" : "whitespace changes shown";
    settle(state);
  } else if (key == "/") {
    state.popup = Prompt{.title = "Search", .key = "/"};
  } else if (key == "ctrl+s") {
    Menu menu = menu_of("Show", {filters.begin(), filters.end()}, key);
    menu.at = state.filter;
    state.popup = std::move(menu);
  } else if (key == "?") {
    state.popup = key_list(state.focus);
  } else {
    return false;
  }
  return true;
}

bool within_letter(char byte) { return (static_cast<unsigned char>(byte) & 0xC0U) == 0x80U; }

void type(Turn& turn, Prompt prompt, std::string_view key) {
  std::string& text = prompt.text;
  if (key == "esc" || key == "enter") {
    turn.state.popup = std::monostate{};
    if (prompt.key == "/" && text.empty()) {
      text = turn.state.search;
    }
    if (key == "enter" && (prompt.key == "r" || !text.empty())) {
      prompt.key == "/" ? find_next(turn.state, text) : answer(turn, prompt);
    }
    return;
  }
  if (key == "backspace") {
    const auto last = std::find_if_not(text.rbegin(), text.rend(), within_letter);
    text.erase(std::max(static_cast<std::size_t>(text.rend() - last), std::size_t{1}) - 1);
  } else if (key == "space") {
    text += ' ';
  } else if (key.size() == 1 || std::ranges::any_of(key, within_letter)) {
    text += key;
  }
  turn.state.popup = std::move(prompt);
}

std::string choose(Turn& turn, Menu menu, std::string_view key) {
  State& state = turn.state;
  if (key == "j" || key == "k") {
    menu.at = moved(menu.at, menu.choices.size(), key == "j");
    state.popup = std::move(menu);
    return {};
  }
  if (key != "enter") {
    state.popup = key == "esc" ? Popup{} : state.popup;
    return {};
  }
  state.popup = std::monostate{};
  if (menu.key == "?") {
    return menu.choices[menu.at].key;
  }
  if (menu.key == "ctrl+p") {
    move_to(turn, menu.at);
  } else if (menu.key == "ctrl+s") {
    state.filter = menu.at;
    state.message =
        (refilter(state) ? "showing: " : "no commit fits: ") + menu.choices[menu.at].label;
  }
  return {};
}
}
}

Turn pressed(State state, std::string_view key) {
  if (key == "ctrl+c") {
    return {.state = std::move(state), .action = Quit{}};
  }
  Turn turn{.state = std::move(state), .action = {}};
  if (std::holds_alternative<Prompt>(turn.state.popup)) {
    tui_detail::type(turn, std::get<Prompt>(turn.state.popup), key);
    return turn;
  }
  std::string name(key == "up" ? "k" : key == "down" ? "j" : key);
  if (std::holds_alternative<Menu>(turn.state.popup)) {
    name = tui_detail::choose(turn, std::get<Menu>(turn.state.popup), name);
  }
  if (!tui_detail::works(name, turn.state.focus)) {
    return turn;
  }
  std::size_t& used = turn.state.uses[name];
  used = std::min(used + 1, tui_detail::learned);
  turn.state.message.clear();
  turn.state.leaving = turn.state.leaving && name == "d";
  if (!tui_detail::go(turn.state, name) && !tui_detail::look(turn, name) &&
      !tui_detail::pick(turn, name)) {
    tui_detail::change(turn, name);
  }
  return turn;
}
}
