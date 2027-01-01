#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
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
#include "core/order/order.hpp"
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

std::optional<EditHistory> carry(const Repo& repo, const Changeset& now, std::string_view text,
                                 const std::string& old_tree, std::span<const std::string> sample) {
  const Result<std::string> old_diff =
      diff_trees(repo, Uncommitted{.base = now.base, .tree = old_tree}, plan_context);
  const Result<std::string> moved =
      diff_trees(repo, Uncommitted{.base = old_tree, .tree = now.tree}, 0);
  if (!old_diff || !moved) {
    return std::nullopt;
  }
  const Result<std::vector<ChangedFile>> old_files =
      files_of(repo, Uncommitted{.base = now.base, .tree = old_tree, .diff = *old_diff});
  if (!old_files) {
    return std::nullopt;
  }
  const std::optional<Log> log = read_log(text, *old_files);
  const std::optional<std::vector<FileDiff>> moves = parse_diff(*moved);
  if (!log || !moves) {
    return std::nullopt;
  }
  Plan kept = carried(*old_files, log->history.now.plan, *moves, now.files);
  const bool empty =
      kept.commits.empty() && !pieces_of(kept).contains(Spot{.held = Held::left_out});
  if (empty || log->history.now.plan ==
                   plan(*old_files, changed_words(*old_files, sample), links_of(*old_files))) {
    return std::nullopt;
  }
  return begun(now, log->history.now.version + 1, std::move(kept));
}

std::string snapshot(const Changeset& changes, const SavedPlan& now) {
  return write_plan_json(changes.files, slots_of(changes.files), now);
}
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
  Result<Changeset> read = read_changeset(*repo_);
  if (!read) {
    return std::unexpected(read.error());
  }
  changes_ = std::move(*read);
  if (changes_.files.empty()) {
    history_ = begun(changes_, 1, Plan{});
    return folder_.replace("plan.json", snapshot(changes_, history_.now));
  }
  const Result<std::string> text = folder_.read_or_empty("ops.jsonl");
  if (!text) {
    return std::unexpected(text.error());
  }
  const std::array<std::string, 2> start = log_start(*text).value_or(std::array<std::string, 2>{});
  const bool same_base = start[0] == changes_.base;
  std::optional<Log> log =
      same_base && start[1] == changes_.tree ? read_log(*text, changes_.files) : std::nullopt;
  if (log) {
    return resume(std::move(*log), *text);
  }
  const Result<Sample> sample = read_sample(*repo_, Uncommitted{.base = changes_.base});
  if (!sample) {
    return std::unexpected(sample.error());
  }
  std::optional<EditHistory> moved =
      same_base ? carry(*repo_, changes_, *text, start[1], sample->texts) : std::nullopt;
  history_ = moved ? std::move(*moved)
                   : begun(changes_, 1,
                           plan(changes_.files, changed_words(changes_.files, sample->texts),
                                changes_.links));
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
  if (folder_.read("plan.json").value_or(std::string()) == now) {
    return {};
  }
  return folder_.replace("plan.json", now);
}

Result<void> Session::take(const Step& step) {
  const std::vector<Slot> slots = slots_of(changes_.files);
  EditHistory next = history_;
  if (!take_step(slots, next, step)) {
    return {};
  }
  const std::string line = log_line(changes_.files, slots, history_.now.version, step);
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
    const Result<void> written = folder_.append("ops.jsonl", line).and_then([&] {
      return folder_.replace("plan.json", snapshot(changes_, next.now));
    });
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
    return std::unexpected(Error{Exit::usage, "the plan changed in another pickygit; press again"});
  });
}

Result<void> Session::read_again() {
  return open(repo_->git.folder).transform([this](Session fresh) {
    *this = std::move(fresh);
    notice_.clear();
  });
}

const std::string& Session::folder() const { return repo_->git.folder; }

const std::string& Session::notice() const { return notice_; }
}
