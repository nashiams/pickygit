#include <algorithm>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/changeset.hpp"
#include "app/finish.hpp"
#include "app/folder.hpp"
#include "app/patiently.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/edit/edit.hpp"
#include "core/group/group.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
EditHistory begun(const Changeset& now, std::uint64_t version, Plan start) {
  SavedPlan saved{.base = now.base, .tree = now.tree, .version = version, .plan = start};
  return EditHistory{.now = std::move(saved), .start = std::move(start), .done = {}, .undone = {}};
}

Plan planned(const Changeset& now, const Reading& read) {
  const Documents words = changed_words(now.files, read.sample.texts);
  return cut(now.files, read.texts, words, now.links, plan(now.files, words, now.links));
}

std::optional<EditHistory> carry(const Repo& repo, const Changeset& now, std::string_view text,
                                 const std::string& old_tree, const Sample& sample) {
  const Result<std::string> old_diff =
      diff_trees(repo, Uncommitted{.base = now.base, .tree = old_tree}, plan_context);
  const Result<std::string> moved =
      diff_trees(repo, Uncommitted{.base = old_tree, .tree = now.tree}, 0);
  if (!old_diff || !moved) {
    return std::nullopt;
  }
  const Result<Reading> old =
      changes_in(repo, Uncommitted{.base = now.base, .tree = old_tree, .diff = *old_diff}, sample);
  if (!old) {
    return std::nullopt;
  }
  const std::optional<Log> log = read_log(text, old->changes.files);
  const std::optional<std::vector<FileDiff>> moves = parse_diff(*moved);
  if (!log || !moves) {
    return std::nullopt;
  }
  Plan kept = carried(old->changes.files, log->history.now.plan, *moves, now.files);
  const bool empty =
      kept.commits.empty() && !pieces_of(kept).contains(Spot{.held = Held::left_out});
  if (empty || log->history.now.plan == planned(old->changes, *old)) {
    return std::nullopt;
  }
  return begun(now, log->history.now.version + 1, std::move(kept));
}
}

std::string snapshot(const Changeset& changes, const SavedPlan& now) {
  return write_plan_json(changes.files, slots_of(changes.files), now);
}

Session::Session(const Repo& found)
    : repo_(std::make_shared<const Repo>(found)), folder_(saved_folder(found)) {}

Result<Session> Session::open(const std::string& path) {
  const Result<Repo> found = find_git(path).and_then([](const Git& git) { return find_repo(git); });
  if (!found) {
    return std::unexpected(found.error());
  }
  Session session(*found);
  return session.folder_.create()
      .and_then([&] {
        return session.folder_.locked([&] {
          return patiently([&] { return finish_apply(*session.repo_, session.folder_); })
              .and_then([&](bool finished) {
                session.notice_ =
                    finished ? "finished an apply that was broken off; your files are untouched"
                             : "";
                return session.load();
              });
        });
      })
      .transform([&session] { return std::move(session); });
}

Result<void> Session::load() {
  Result<Reading> read = read_changeset(*repo_);
  if (!read) {
    return std::unexpected(read.error());
  }
  changes_ = std::move(read->changes);
  if (changes_.files.empty()) {
    history_ = begun(changes_, 1, Plan{});
    return folder_.replace("plan.json", snapshot(changes_, history_.now));
  }
  const Result<std::string> text = folder_.read_or_empty("ops.jsonl");
  if (!text) {
    return std::unexpected(text.error());
  }
  const SavedPlan start = log_start(*text).value_or(SavedPlan{});
  const bool same_base = start.base == changes_.base;
  const bool touched = same_base && (start.version != 1 || std::ranges::count(*text, '\n') > 1);
  std::optional<Log> log =
      same_base && start.tree == changes_.tree ? read_log(*text, changes_.files) : std::nullopt;
  if (log) {
    return resume(std::move(*log), *text);
  }
  std::optional<EditHistory> moved =
      touched ? carry(*repo_, changes_, *text, start.tree, read->sample) : std::nullopt;
  history_ = moved ? std::move(*moved) : begun(changes_, 1, planned(changes_, *read));
  log_ = snapshot(changes_, history_.now);
  return folder_.replace("ops.jsonl", log_).and_then([this] {
    return folder_.replace("plan.json", log_);
  });
}

Result<void> Session::resume(Log log, const std::string& text) {
  if (log.good < text.size()) {
    const Result<void> cut = folder_.cut("ops.jsonl", log.good);
    if (!cut) {
      return cut;
    }
  }
  history_ = std::move(log.history);
  log_ = text.substr(0, log.good);
  const std::string now = snapshot(changes_, history_.now);
  const bool written = folder_.read("plan.json") == now;
  return written ? Result<void>() : folder_.replace("plan.json", now);
}

Result<void> Session::take(const Step& step, bool agent, bool renumbers) {
  const std::vector<Slot> slots = slots_of(changes_.files);
  EditHistory next = history_;
  if (!take_step(slots, next, step)) {
    return {};
  }
  const std::string line = log_line(changes_.files, slots, history_.now.version, step, agent);
  bool same{};
  const Result<void> taken = folder_.locked([&]() -> Result<void> {
    const Result<std::string> text = folder_.read_or_empty("ops.jsonl");
    if (!text) {
      return std::unexpected(text.error());
    }
    same = *text == log_;
    if (!same) {
      return {};
    }
    const std::string plan = snapshot(changes_, next.now);
    const bool seen =
        agent && !renumbers && next.now.plan.commits.size() == history_.now.plan.commits.size();
    const Result<void> written =
        folder_.append("ops.jsonl", line)
            .and_then([&] { return seen ? folder_.replace("seen", plan) : Result<void>(); })
            .and_then([&] { return folder_.replace("plan.json", plan); });
    if (!written) {
      return folder_.cut("ops.jsonl", log_.size())
          .and_then([&written] { return written; })
          .transform_error([&written](const Error&) { return written.error(); });
    }
    history_ = std::move(next);
    log_ += line;
    return {};
  });
  if (!taken || same) {
    return taken;
  }
  return read_again().and_then([]() -> Result<void> {
    return std::unexpected(Error{Exit::usage, "the plan changed in another pickygit; try again"});
  });
}

Result<void> Session::read_again() {
  return open(repo_->git.folder).transform([this](Session fresh) {
    *this = std::move(fresh);
    notice_.clear();
  });
}

const std::string& Session::folder() const { return repo_->git.folder; }
}
