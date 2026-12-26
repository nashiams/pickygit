#include <array>
#include <cerrno>
#include <chrono>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <ostream>
#include <sstream>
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
#include "core/json/log_json.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
constexpr std::chrono::seconds lock_wait{2};
constexpr std::chrono::milliseconds lock_pause{10};

std::unexpected<Error> cannot_write(const Session& session, std::string_view name,
                                    const std::string& reason) {
  return std::unexpected(Error{
      Exit::usage, "cannot write " + session.shown + "/" + std::string(name) + ": " + reason});
}

std::string text_of(const std::filesystem::path& path) {
  const std::ifstream in(path, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

std::error_code written(const std::filesystem::path& path, const std::string& text,
                        std::ios::openmode mode) {
  std::ofstream out(path, std::ios::binary | mode);
  if (out << text << std::flush) {
    return {};
  }
  return {errno, std::generic_category()};
}

Result<void> replaced(const Session& session, std::string_view name, const std::string& text) {
  const std::filesystem::path path = session.place / name;
  std::filesystem::path temp = path;
  temp += ".tmp";
  std::error_code error = written(temp, text, std::ios::trunc);
  if (!error) {
    std::filesystem::rename(temp, path, error);
  }
  if (error) {
    std::error_code ignored;
    static_cast<void>(std::filesystem::remove(temp, ignored));
    return cannot_write(session, name, error.message());
  }
  return {};
}

template <class Work>
auto locked(const Session& session, const Work& work) -> decltype(work()) {
  const std::filesystem::path lock = session.place / "plan.lock";
  const auto deadline = std::chrono::steady_clock::now() + lock_wait;
  std::error_code error;
  while (!std::filesystem::create_directory(lock, error)) {
    if (std::chrono::steady_clock::now() >= deadline) {
      return cannot_write(
          session, "plan.lock",
          error ? error.message() : "another pickygit is writing; delete it if none is");
    }
    std::this_thread::sleep_for(lock_pause);
  }
  auto result = work();
  static_cast<void>(std::filesystem::remove(lock, error));
  return result;
}

History begun(SavedPlan saved) {
  Plan start = saved.plan;
  return History{.now = std::move(saved), .start = std::move(start), .done = {}, .undone = {}};
}

std::optional<History> carry(const Repo& repo, const Session& session, std::string_view text,
                             const std::string& old_tree) {
  const SavedPlan& now = session.history.now;
  const Result<std::string> old_diff = diff_trees(repo, now.base, old_tree, plan_context);
  if (!old_diff) {
    return std::nullopt;
  }
  const Result<std::string> moved = diff_trees(repo, old_tree, now.tree, 0);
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
  return begun(
      SavedPlan{.base = now.base,
                .tree = now.tree,
                .version = log->history.now.version + 1,
                .plan = carried(*old_files, log->history.now.plan, *moves, session.files)});
}

Result<void> opened(const Repo& repo, Session& session) {
  const std::filesystem::path path = session.place / "ops.jsonl";
  const std::string text = text_of(path);
  const std::array<std::string, 2> start = log_start(text).value_or(std::array<std::string, 2>{});
  const SavedPlan& now = session.history.now;
  const bool same_base = start[0] == now.base;
  std::optional<Log> log =
      same_base && start[1] == now.tree ? read_log(text, session.files) : std::nullopt;
  if (log) {
    std::error_code error;
    if (log->good < text.size()) {
      std::filesystem::resize_file(path, log->good, error);
    }
    session.history = std::move(log->history);
    session.log = text.substr(0, log->good);
    return error ? cannot_write(session, "ops.jsonl", error.message()) : Result<void>{};
  }
  std::optional<History> moved = same_base ? carry(repo, session, text, start[1]) : std::nullopt;
  session.history =
      moved ? *std::move(moved)
            : begun(SavedPlan{
                  .base = now.base, .tree = now.tree, .version = 1, .plan = plan(session.files)});
  session.log = write_plan_json(session.files, session.history.now);
  return replaced(session, "ops.jsonl", session.log).and_then([&session] {
    return replaced(session, "plan.json", session.log);
  });
}
}

Result<Session> open_session(const std::string& folder) {
  const Result<Repo> repo =
      find_git(folder).and_then([](const Git& git) { return find_repo(git); });
  const Result<Uncommitted> change = repo.and_then(read_change);
  Result<std::vector<ChangedFile>> files =
      change.and_then([&repo](const Uncommitted& read) { return files_of(*repo, read); });
  if (!files) {
    return std::unexpected(files.error());
  }
  Session session{.folder = folder,
                  .place = git_path(*repo, "pickygit"),
                  .shown = repo->git_dir + "/pickygit",
                  .branch = change->branch,
                  .files = std::move(*files),
                  .history = begun(SavedPlan{.base = change->base, .tree = change->tree}),
                  .log = {}};
  return locked(session, [&] { return opened(*repo, session); }).transform([&session] {
    return std::move(session);
  });
}

Result<void> take(Session& session, const Step& step) {
  History next = session.history;
  if (!take_step(slots_of(session.files), next, step)) {
    return {};
  }
  const std::string line = log_line(session.files, session.history.now.version, step);
  const std::filesystem::path path = session.place / "ops.jsonl";
  const Result<bool> same = locked(session, [&]() -> Result<bool> {
    if (text_of(path) != session.log) {
      return false;
    }
    std::error_code error = written(path, line, std::ios::app);
    Result<void> saved =
        error ? cannot_write(session, "ops.jsonl", error.message())
              : replaced(session, "plan.json", write_plan_json(session.files, next.now));
    if (!saved) {
      std::filesystem::resize_file(path, session.log.size(), error);
      return std::unexpected(saved.error());
    }
    return true;
  });
  if (same && *same) {
    session.history = std::move(next);
    session.log += line;
    return {};
  }
  Result<Session> again =
      same ? open_session(session.folder) : Result<Session>(std::unexpected(same.error()));
  if (!again) {
    return std::unexpected(again.error());
  }
  session = *std::move(again);
  return std::unexpected(Error{Exit::usage, "the plan changed in another pickygit; press again"});
}
}
