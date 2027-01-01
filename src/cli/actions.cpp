#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "actions.hpp"
#include "app/changeset.hpp"
#include "app/editor.hpp"
#include "app/hints.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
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

void show_plan(const Session& session, State& state) {
  const Changeset& changes = session.changes();
  state = reopened(std::move(state), changes.files, slots_of(changes.files), session.saved().plan,
                   changes.style);
}

Result<void> shown(const Session& session, State& state, const Result<void>& taken) {
  show_plan(session, state);
  return taken ? taken : show_repo(session, state).and_then([&taken] { return taken; });
}

Result<void> perform(Session&, State&, const std::monostate&) { return {}; }

Result<void> perform(Session&, State& state, const Quit&) {
  write_hint_counts(state.uses);
  return {};
}

Result<void> perform(Session& session, State& state, const Step& step) {
  return shown(session, state, session.take(step));
}

Result<void> perform(Session& session, State& state, const OpenFile& file) {
  const Result<void> edited = edit_file(session.repo(), file.path, file.line);
  const Result<void> read = session.read_again();
  show_plan(session, state);
  const Result<void> read_repo = read ? show_repo(session, state) : read;
  return edited ? read_repo : edited;
}

Result<void> perform(Session& session, State& state, const EditMessage& message) {
  const std::uint64_t version = session.saved().version;
  const std::string& body = session.saved().plan.commits[message.commit].body;
  const Result<void> reworded =
      edit_message(session.repo(), state.plan[message.commit].title +
                                       (body.empty() ? std::string() : "\n\n" + body))
          .and_then([&session, &message](const std::string& text) {
            const std::size_t end = text.find('\n');
            const std::size_t start = std::min(text.find_first_not_of('\n', end), text.size());
            return session.take(Edit{Reword{.commit = message.commit,
                                            .title = text.substr(0, end),
                                            .body = text.substr(start)}});
          });
  if (session.saved().version == version) {
    state.message = "title unchanged";
  }
  return shown(session, state, reworded);
}

Result<void> perform(Session& session, State& state, const ReadText& wanted) {
  return file_text(session.repo(), state.files[wanted.file]).transform([&state](std::string text) {
    state.text = std::move(text);
  });
}

Result<void> perform(Session&, State&, const PrepareApply&) {
  return std::unexpected(Error{Exit::usage, "this build cannot write commits yet"});
}

Result<void> perform(Session&, State&, const CancelApply&) { return {}; }

Result<void> perform(Session&, State&, const WriteCommits&) { return {}; }
}

Result<void> show_repo(const Session& session, State& state) {
  state.repo = session.folder().substr(session.folder().rfind('/') + 1);
  state.branch = session.changes().branch.value_or(std::string());
  return recent_log(session.repo()).transform([&state](const std::string& log) {
    state.log = log_rows(log);
  });
}

State carry_out(Session& session, State state, const Action& action) {
  const Result<void> done = std::visit(
      [&session, &state](const auto& asked) { return perform(session, state, asked); }, action);
  if (!done) {
    state.message = done.error().message;
    state.popup = std::monostate{};
  }
  return state;
}
}
