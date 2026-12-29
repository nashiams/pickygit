#include <algorithm>
#include <cstddef>
#include <expected>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "app/editor.hpp"
#include "app/hints.hpp"
#include "app/plan.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "screen.hpp"
#include "tui/tui.hpp"
namespace pickygit {
namespace {
std::vector<LogRow> log_rows(std::string_view log) {
  std::vector<LogRow> rows{};
  for (const auto line : std::views::split(log, '\n')) {
    const std::string_view row(line.begin(), line.end());
    if (!row.empty()) {
      const std::size_t space = row.find(' ');
      rows.push_back(
          {.id = std::string(row.substr(0, space)), .subject = std::string(row.substr(space + 1))});
    }
  }
  return rows;
}

Result<void> show_repo(const Session& session, State& state) {
  state.repo = session.folder.substr(session.folder.rfind('/') + 1);
  state.branch = session.branch.value_or(std::string());
  return recent_log(*session.repo).transform([&state](const std::string& log) {
    state.log = log_rows(log);
  });
}

void show_plan(const Session& session, State& state) {
  state = reopened(std::move(state), session.files, session.slots, session.history.now.plan,
                   session.style);
}

Result<void> read_again(Session& session, State& state) {
  Result<Session> read = open_session(session.folder);
  if (read) {
    session = std::move(*read);
  }
  show_plan(session, state);
  return read ? show_repo(session, state) : std::unexpected(read.error());
}

Result<void> reword(Session& session, const State& state, std::uint32_t commit) {
  const std::string& body = session.history.now.plan.commits[commit].body;
  return edit_message(*session.repo,
                      state.plan[commit].title + (body.empty() ? std::string() : "\n\n" + body))
      .and_then([&session, commit](const std::string& text) {
        const std::size_t end = text.find('\n');
        const std::size_t start = std::min(text.find_first_not_of('\n', end), text.size());
        return take(session, Edit{Reword{.commit = commit,
                                         .title = text.substr(0, end),
                                         .body = text.substr(start)}});
      });
}

Result<void> perform(Session&, State&, const std::monostate&) { return {}; }

Result<void> perform(Session&, State& state, const Quit&) {
  write_hint_counts(state.uses);
  return {};
}

Result<void> shown(Session& session, State& state, const Result<void>& taken) {
  show_plan(session, state);
  return taken ? taken : show_repo(session, state).and_then([&taken] { return taken; });
}

Result<void> perform(Session& session, State& state, const Step& step) {
  return shown(session, state, take(session, step));
}

Result<void> perform(Session& session, State& state, const OpenFile& file) {
  const Result<void> edited = edit_file(*session.repo, file.path, file.line);
  const Result<void> read = read_again(session, state);
  return edited ? read : edited;
}

Result<void> perform(Session& session, State& state, const EditMessage& message) {
  const auto version = session.history.now.version;
  const Result<void> reworded = reword(session, state, message.commit);
  if (session.history.now.version == version) {
    state.message = "title unchanged";
  }
  return shown(session, state, reworded);
}

Result<void> perform(Session& session, State& state, const ReadText& wanted) {
  return file_text(*session.repo, state.files[wanted.file]).transform([&state](std::string text) {
    state.text = std::move(text);
  });
}
}

Result<int> open_screen(Session session) {
  State state = opened(session.files, session.history.now.plan, session.style);
  state.uses = read_hint_counts();
  const Respond respond = [&session](State now, const Action& action) {
    const Result<void> done = std::visit(
        [&session, &now](const auto& asked) { return perform(session, now, asked); }, action);
    if (!done) {
      now.message = done.error().message;
    }
    return now;
  };
  return show_repo(session, state).transform([&state, &respond] {
    return review(std::move(state), respond);
  });
}
}
