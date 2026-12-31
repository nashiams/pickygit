#include <array>
#include <chrono>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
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
#include "files.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"
#include "system.hpp"
namespace pickygit {
namespace {
constexpr std::chrono::seconds lock_wait{2};
constexpr std::chrono::milliseconds lock_pause{10};

std::unexpected<Error> cannot(std::string_view verb, const Session& session, std::string_view name,
                              const std::string& reason) {
  return std::unexpected(Error{Exit::usage, "cannot " + std::string(verb) + " " + session.shown +
                                                "/" + std::string(name) + ": " + reason});
}

Result<std::string> text_of(const Session& session, std::string_view name) {
  std::expected<std::string, std::error_code> text = app_detail::read_text(session.place / name);
  if (text) {
    return std::move(*text);
  }
  if (text.error() == std::errc::no_such_file_or_directory) {
    return std::string();
  }
  return cannot("read", session, name, text.error().message());
}

std::error_code appended(const std::filesystem::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary | std::ios::app);
  if (out << text << std::flush) {
    return {};
  }
  return app_detail::stream_error();
}

Result<void> replaced(const Session& session, std::string_view name, const std::string& text) {
  const std::error_code error = app_detail::replaced(session.place / name, text);
  if (error) {
    return cannot("write", session, name, error.message());
  }
  return {};
}

template <class Work>
auto locked(const Session& session, const Work& work) -> decltype(work()) {
  const auto began = std::chrono::steady_clock::now();
  const std::expected<int, std::error_code> busy = std::unexpected(std::error_code());
  std::expected<int, std::error_code> lock = busy;
  for (const auto pause : std::views::iota(std::chrono::seconds::rep{}, lock_wait / lock_pause)) {
    if (lock == busy) {
      std::this_thread::sleep_until(began + pause * lock_pause);
      lock = app_detail::try_lock(session.place / "plan.lock");
    }
  }
  if (!lock) {
    return cannot("write", session, "plan.lock",
                  lock == busy ? "another pickygit is writing; try again when it's done"
                               : lock.error().message());
  }
  auto result = work();
  app_detail::unlock(*lock);
  return result;
}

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

Result<void> logged(Session& session, Log log, const std::string& text) {
  std::error_code error;
  if (log.good < text.size()) {
    std::filesystem::resize_file(session.place / "ops.jsonl", log.good, error);
  }
  if (error) {
    return cannot("write", session, "ops.jsonl", error.message());
  }
  session.history = std::move(log.history);
  session.log = text.substr(0, log.good);
  const std::string snapshot = write_plan_json(session.files, session.slots, session.history.now);
  if (text_of(session, "plan.json").value_or(std::string()) == snapshot) {
    return {};
  }
  return replaced(session, "plan.json", snapshot);
}

Result<void> opened(const Repo& repo, const Uncommitted& change, Session& session) {
  if (session.files.empty()) {
    return replaced(session, "plan.json",
                    write_plan_json(session.files, session.slots, session.history.now));
  }
  const Result<std::string> text = text_of(session, "ops.jsonl");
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
  session.log = write_plan_json(session.files, session.slots, session.history.now);
  return replaced(session, "ops.jsonl", session.log).and_then([&session] {
    return replaced(session, "plan.json", session.log);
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
                  .place = git_path(*repo, "pickygit"),
                  .shown = repo->git_dir + "/pickygit",
                  .branch = {},
                  .files = {},
                  .slots = {},
                  .style = {},
                  .history = {},
                  .log = {}};
  std::error_code error;
  std::filesystem::create_directory(session.place, error);
  if (error) {
    return std::unexpected(
        Error{Exit::usage, "cannot write " + session.shown + ": " + error.message()});
  }
  return locked(session, [&] { return read_into(*repo, session); }).transform([&session] {
    return std::move(session);
  });
}

Result<void> take(Session& session, const Step& step) {
  EditHistory next = session.history;
  if (!take_step(session.slots, next, step)) {
    return {};
  }
  const std::string line =
      log_line(session.files, session.slots, session.history.now.version, step);
  const std::filesystem::path path = session.place / "ops.jsonl";
  const Result<bool> same = locked(session, [&]() -> Result<bool> {
    const Result<std::string> text = text_of(session, "ops.jsonl");
    if (!text) {
      return std::unexpected(text.error());
    }
    if (*text != session.log) {
      return false;
    }
    std::error_code error = appended(path, line);
    Result<void> saved = error ? cannot("write", session, "ops.jsonl", error.message())
                               : replaced(session, "plan.json",
                                          write_plan_json(session.files, session.slots, next.now));
    if (!saved) {
      std::filesystem::resize_file(path, session.log.size(), error);
      return std::unexpected(saved.error());
    }
    session.history = std::move(next);
    session.log += line;
    return true;
  });
  if (same && *same) {
    return {};
  }
  Result<Session> again =
      same ? open_session(session.folder) : Result<Session>(std::unexpected(same.error()));
  if (!again) {
    return std::unexpected(again.error());
  }
  session = std::move(*again);
  return std::unexpected(Error{Exit::usage, "the plan changed in another pickygit; press again"});
}
}
