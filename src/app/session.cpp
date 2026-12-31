#include <array>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/edit/edit.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
EditHistory begun(SavedPlan saved) {
  Plan start = saved.plan;
  return EditHistory{.now = std::move(saved), .start = std::move(start), .done = {}, .undone = {}};
}

std::optional<EditHistory> carry(const Repo& repo, const Session& session, std::string_view text,
                                 const std::string& old_tree, std::span<const std::string> sample) {
  const SavedPlan& now = session.history.now;
  const Result<std::string> old_diff =
      diff_trees(repo, Uncommitted{.base = now.base, .tree = old_tree}, plan_context);
  if (!old_diff) {
    return std::nullopt;
  }
  const Result<std::string> moved =
      diff_trees(repo, Uncommitted{.base = old_tree, .tree = now.tree}, 0);
  if (!moved) {
    return std::nullopt;
  }
  const Result<std::vector<ChangedFile>> old_files =
      files_of(repo, Uncommitted{.base = now.base, .tree = old_tree, .diff = *old_diff});
  if (!old_files) {
    return std::nullopt;
  }
  const std::optional<Log> log = read_log(text, *old_files);
  if (!log) {
    return std::nullopt;
  }
  const std::optional<std::vector<FileDiff>> moves = parse_diff(*moved);
  if (!moves) {
    return std::nullopt;
  }
  Plan kept = carried(*old_files, log->history.now.plan, *moves, session.files);
  const bool empty =
      kept.commits.empty() && !pieces_of(kept).contains(Spot{.held = Held::left_out});
  if (empty || log->history.now.plan == plan(*old_files, sample)) {
    return std::nullopt;
  }
  return begun(SavedPlan{.base = now.base,
                         .tree = now.tree,
                         .version = log->history.now.version + 1,
                         .plan = std::move(kept)});
}

std::string snapshot(const Session& session, const SavedPlan& now) {
  return write_plan_json(session.files, session.slots, now);
}

Result<void> logged(Session& session, Log log, const std::string& text) {
  if (log.good < text.size()) {
    const Result<void> cut = session.saved.cut("ops.jsonl", log.good);
    if (!cut) {
      return cut;
    }
  }
  session.history = std::move(log.history);
  session.log = text.substr(0, log.good);
  const std::string now = snapshot(session, session.history.now);
  if (session.saved.read("plan.json").value_or(std::string()) == now) {
    return {};
  }
  return session.saved.replace("plan.json", now);
}

Result<void> opened(const Repo& repo, const Uncommitted& change, Session& session) {
  if (session.files.empty()) {
    return session.saved.replace("plan.json", snapshot(session, session.history.now));
  }
  const Result<std::string> text = session.saved.read_or_empty("ops.jsonl");
  if (!text) {
    return std::unexpected(text.error());
  }
  const std::array<std::string, 2> start = log_start(*text).value_or(std::array<std::string, 2>{});
  const SavedPlan& now = session.history.now;
  const bool same_base = start[0] == now.base;
  std::optional<Log> log =
      same_base && start[1] == now.tree ? read_log(*text, session.files) : std::nullopt;
  if (log) {
    return logged(session, std::move(*log), *text);
  }
  const Result<std::vector<std::string>> sample = read_sample(repo, change);
  if (!sample) {
    return std::unexpected(sample.error());
  }
  std::optional<EditHistory> moved =
      same_base ? carry(repo, session, *text, start[1], *sample) : std::nullopt;
  session.history = moved ? std::move(*moved)
                          : begun(SavedPlan{.base = now.base,
                                            .tree = now.tree,
                                            .version = 1,
                                            .plan = plan(session.files, *sample)});
  session.log = snapshot(session, session.history.now);
  return session.saved.replace("ops.jsonl", session.log).and_then([&session] {
    return session.saved.replace("plan.json", session.log);
  });
}

Result<void> read_into(const Repo& repo, Session& session) {
  const Result<Uncommitted> change = read_change(repo);
  Result<std::vector<ChangedFile>> files =
      change.and_then([&repo](const Uncommitted& read) { return files_of(repo, read); });
  if (!files) {
    return std::unexpected(files.error());
  }
  const Result<History> commits = read_history(repo, *change);
  if (!commits) {
    return std::unexpected(commits.error());
  }
  session.branch = change->branch;
  session.files = std::move(*files);
  session.slots = slots_of(session.files);
  session.style = style_of(*commits);
  session.history = begun(SavedPlan{.base = change->base, .tree = change->tree});
  return opened(repo, *change, session);
}
}

Result<Session> open_session(const std::string& folder) {
  const Result<Repo> repo =
      find_git(folder).and_then([](const Git& git) { return find_repo(git); });
  if (!repo) {
    return std::unexpected(repo.error());
  }
  Session session{.repo = std::make_shared<const Repo>(*repo),
                  .folder = repo->git.folder,
                  .saved = saved_folder(*repo),
                  .branch = {},
                  .files = {},
                  .slots = {},
                  .style = {},
                  .history = {},
                  .log = {}};
  return session.saved.create()
      .and_then([&] { return session.saved.locked([&] { return read_into(*repo, session); }); })
      .transform([&session] { return std::move(session); });
}

Result<void> take(Session& session, const Step& step) {
  EditHistory next = session.history;
  if (!take_step(session.slots, next, step)) {
    return {};
  }
  const std::string line =
      log_line(session.files, session.slots, session.history.now.version, step);
  bool same{};
  const Result<void> taken = session.saved.locked([&]() -> Result<void> {
    const Result<std::string> text = session.saved.read_or_empty("ops.jsonl");
    if (!text) {
      return std::unexpected(text.error());
    }
    same = *text == session.log;
    if (!same) {
      return {};
    }
    const Result<void> written = session.saved.append("ops.jsonl", line).and_then([&] {
      return session.saved.replace("plan.json", snapshot(session, next.now));
    });
    if (!written) {
      return session.saved.cut("ops.jsonl", session.log.size())
          .and_then([&written] { return written; })
          .transform_error([&written](const Error&) { return written.error(); });
    }
    session.history = std::move(next);
    session.log += line;
    return {};
  });
  if (!taken || same) {
    return taken;
  }
  Result<Session> again = open_session(session.folder);
  if (!again) {
    return std::unexpected(again.error());
  }
  session = std::move(*again);
  return std::unexpected(Error{Exit::usage, "the plan changed in another pickygit; press again"});
}
}
