#include <utility>

#include "actions.hpp"
#include "app/hints.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "screen.hpp"
#include "tui/tui.hpp"
namespace pickygit {
Result<int> open_screen(Session session, bool applies) {
  const Changeset& changes = session.changes();
  State state = opened(changes.files, changes.links, session.saved().plan, changes.style);
  if (applies) {
    state = pressed(std::move(state), "m").state;
  }
  state.uses = read_hint_counts();
  state.message = session.notice();
  return show_repo(session, state).transform([&session, &state] {
    Prepared prepared{};
    return review(std::move(state), [&session, &prepared](State now, const Action& action) {
      return carry_out(session, prepared, std::move(now), action);
    });
  });
}
}
