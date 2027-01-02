#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "actions.hpp"
#include "app/changeset.hpp"
#include "app/editor.hpp"
#include "app/folder.hpp"
#include "app/hints.hpp"
#include "app/session.hpp"
#include "apply/preparation.hpp"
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

ApplyProblem told(const Refusal& problem) {
  ApplyProblem out{
      .what = "#" + std::to_string(problem.commit + 1) +
              (problem.build ? " the build fails" : " the commit-msg hook refuses the title"),
      .lines = problem.lines};
  out.lines.push_back("all of it: " + problem.log);
  return out;
}

void show_plan(const Session& session, State& state) {
  const Changeset& changes = session.changes();
  state = reopened(std::move(state), changes.files, changes.links, slots_of(changes.files),
                   session.saved().plan, changes.style);
}

Result<void> shown(const Session& session, State& state, const Result<void>& taken) {
  show_plan(session, state);
  return taken ? taken : show_repo(session, state).and_then([&taken] { return taken; });
}

bool overtaken(const Session& session) {
  const Result<std::string> text = saved_folder(session.repo()).read("plan.json");
  return text && *text != snapshot(session.changes(), session.saved());
}

Result<void> caught_up(Session& session, State& state) {
  const Result<void> read = session.read_again();
  show_plan(session, state);
  state.message = "the plan changed in another pickygit; try again";
  state.popup = std::monostate{};
  return read.and_then([&] { return show_repo(session, state); });
}

Result<void> perform(Session&, Prepared&, State&, const std::monostate&) { return {}; }

Result<void> perform(Session&, Prepared&, State& state, const Quit&) {
  write_hint_counts(state.uses);
  return {};
}

Result<void> perform(Session& session, Prepared&, State& state, const Step& step) {
  return shown(session, state, session.take(step));
}

Result<void> perform(Session& session, Prepared&, State& state, const OpenFile& file) {
  const Result<void> edited = edit_file(session.repo(), file.path, file.line);
  const Result<void> read = session.read_again();
  show_plan(session, state);
  const Result<void> read_repo = read ? show_repo(session, state) : read;
  return edited ? read_repo : edited;
}

Result<void> perform(Session& session, Prepared&, State& state, const EditMessage& message) {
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
  return overtaken(session) ? caught_up(session, state) : shown(session, state, reworded);
}

Result<void> perform(Session& session, Prepared&, State& state, const ReadText& wanted) {
  return file_text(session.repo(), state.files[wanted.file]).transform([&state](std::string text) {
    state.text = std::move(text);
  });
}

Result<void> perform(Session& session, Prepared& prepared, State& state, const PrepareApply&) {
  Preparation& preparing = prepared ? *prepared : prepared.emplace(session);
  return preparing.work().transform([&preparing, &state] {
    const Progress& now = preparing.progress();
    ApplyPopup& popup = std::get<ApplyPopup>(state.popup);
    popup.stage = now.stage == Stage::ready    ? ApplyStage::ready
                  : now.stage == Stage::builds ? ApplyStage::builds
                  : now.stage == Stage::trees  ? ApplyStage::trees
                                               : ApplyStage::titles;
    popup.done = now.done;
    popup.command = now.command;
    popup.signs = now.signs;
    popup.warnings = now.warnings;
    for (std::size_t at = popup.problems.size(); at < now.problems.size(); ++at) {
      popup.problems.push_back(told(now.problems[at]));
    }
  });
}

Result<void> perform(Session&, Prepared&, State&, const CancelApply&) { return {}; }

Result<void> perform(Session& session, Prepared& prepared, State& state, const WriteCommits&) {
  const Result<std::string> written = apply(session, prepared.value());
  state.message = written_words(state.plan.size(), written.value_or(""));
  show_plan(session, state);
  return show_repo(session, state).and_then([&written] {
    return written.transform([](const std::string&) {});
  });
}
}

Result<void> show_repo(const Session& session, State& state) {
  state.repo = session.folder().substr(session.folder().rfind('/') + 1);
  state.branch = session.changes().branch.value_or(std::string());
  return recent_log(session.repo()).transform([&state](const std::string& log) {
    state.log = log_rows(log);
  });
}

State carry_out(Session& session, Prepared& prepared, State state, const Action& action) {
  const bool checks_itself = std::holds_alternative<Quit>(action) ||
                             std::holds_alternative<PrepareApply>(action) ||
                             std::holds_alternative<WriteCommits>(action);
  const Result<void> done =
      !checks_itself && overtaken(session)
          ? caught_up(session, state)
          : std::visit([&](const auto& asked) { return perform(session, prepared, state, asked); },
                       action);
  if (!done) {
    state.message = done.error().message;
    state.popup = std::monostate{};
  }
  if (!std::holds_alternative<ApplyPopup>(state.popup)) {
    prepared.reset();
  }
  return state;
}
}
