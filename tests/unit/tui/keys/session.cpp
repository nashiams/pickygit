#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
#include "edits.hpp"
#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
KeySession session_of(const std::vector<ChangedFile>& files, const Plan& planned,
                      const Style& style) {
  return {.files = files,
          .links = no_links(files),
          .style = style,
          .history = {.now = {.plan = planned}, .start = planned},
          .state = opened(files, no_links(files), planned, style)};
}

KeySession linked_session(const std::vector<Change>& changes, const Plan& planned) {
  KeySession session = session_of(files_of(changes), planned);
  session.links = links_of(changes);
  session.state = opened(session.files, session.links, planned, session.style);
  return session;
}

KeySession four() {
  return session_of(
      {Change("a.ts").hunk(1, 1, {" one", "-two", "+TWO", " three"}).hunk(20, 20, {"-far", "+FAR"}),
       added("b.ts").hunk(0, 1, {"+b1", "+b2", "+b3"}), Change("c.ts").hunk(5, 5, {"-c", "+C"}),
       added("lib/d.ts").hunk(0, 1, {"+d"})},
      placed({1, 1, 0, 2, 3}));
}

void press(KeySession& session, const std::vector<std::string>& keys) {
  for (const std::string& key : keys) {
    Turn turn = pressed(std::move(session.state), key);
    session.state = std::move(turn.state);
    session.action = std::move(turn.action);
    if (std::holds_alternative<Step>(session.action)) {
      const std::vector<Slot> slots = slots_of(session.files);
      const bool stepped = take_step(slots, session.history, std::get<Step>(session.action));
      CHECK((stepped || !std::holds_alternative<Edit>(std::get<Step>(session.action))));
      session.state = reopened(std::move(session.state), session.files, session.links, slots,
                               session.history.now.plan, session.style);
    }
    if (std::holds_alternative<ReadText>(session.action)) {
      session.state.text = session.text;
    }
  }
}

void type(KeySession& session, std::string_view text) {
  for (const char letter : text) {
    press(session, {letter == ' ' ? std::string("space") : std::string(1, letter)});
  }
}

void choose(KeySession& session, std::string_view label) {
  REQUIRE(std::holds_alternative<Menu>(session.state.popup));
  const Menu menu = std::get<Menu>(session.state.popup);
  const auto found = std::ranges::find_if(
      menu.choices, [label](const Choice& choice) { return choice.label.starts_with(label); });
  REQUIRE(found != menu.choices.end());
  const auto to = static_cast<std::size_t>(found - menu.choices.begin());
  press(session, std::vector<std::string>(to > menu.at ? to - menu.at : menu.at - to,
                                          to > menu.at ? "j" : "k"));
  press(session, {"enter"});
}

std::string bar(const KeySession& session) {
  return rows_of(render(session.state, {124, 36})).back();
}

std::vector<std::string> laid_out(const KeySession& session) {
  return laid_out(session.files, session.history.now.plan);
}

std::vector<std::string> patch_of(const KeySession& session) {
  State state = session.state;
  state.view = View::full;
  state.flipped = true;
  const std::vector<std::string> rows = rows_of(render(state, {124, 60}));
  const std::string edge = "│";
  std::vector<std::string> out{};
  for (const std::string& row : rows) {
    const std::size_t last = row.rfind(edge);
    if (row.starts_with("│") || row.starts_with("▌")) {
      const std::string inside = row.substr(edge.size(), last - edge.size());
      const std::string text = inside.substr(0, inside.find_last_not_of(' ') + 1);
      out.push_back((row.starts_with("▌") ? "▌" : "") + text);
    }
  }
  const auto path = std::ranges::find(out, " " + state.files[state.open].new_path);
  out.erase(out.begin(), path);
  while (!out.empty() && out.back().empty()) {
    out.pop_back();
  }
  return out;
}
}
