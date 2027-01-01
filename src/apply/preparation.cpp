#include <expected>
#include <filesystem>
#include <optional>
#include <ranges>
#include <system_error>

#include "app/folder.hpp"
#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "builds.hpp"
#include "commits.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
#include "git/write/commits.hpp"
#include "output.hpp"
#include "planned.hpp"
#include "turns.hpp"
namespace pickygit {
namespace {
bool clean(const std::string& message) {
  const std::size_t end = message.find_last_not_of(" \t\n\r") + 1;
  return end != 0 && message.substr(end) == "\n" && message.find('\n') == end;
}
}

class Preparation::Work {
 public:
  explicit Work(const Session& session);
  const Progress& progress() const { return progress_; }
  Result<void> step() { return turns_.step(); }
  Result<std::string> apply() const;

 private:
  Result<void> begin();
  Result<void> hold();
  void check_titles(const GitCommand& hook);
  Result<void> title_checked(std::size_t commit, int code, const std::string& log);
  Result<void> write_trees();
  void build(const std::vector<Draft>& drafts);
  Result<void> enter(Stage stage);

  const Session planned_;
  SavedFolder folder_;
  Progress progress_{};
  Lock lock_{};
  std::vector<ReadyCommit> commits_{};
  std::optional<Builds> builds_{};
  Turns turns_{};
};

Preparation::Preparation(const Session& session) : work_(std::make_shared<Work>(session)) {}

const Progress& Preparation::progress() const { return work_->progress(); }

Result<void> Preparation::work() { return work_->step(); }

Result<std::string> apply(Session& session, const Preparation& prepared) {
  Result<std::string> backup = prepared.work_->apply();
  const Result<void> read = session.read_again();
  if (backup && !read) {
    return std::unexpected(
        Error{read.error().exit,
              "the commits are written; start pickygit again to finish: " + read.error().message});
  }
  return backup;
}

Preparation::Work::Work(const Session& session)
    : planned_(session), folder_(saved_folder(session.repo()).inside("apply")) {
  for (const std::string& message : messages_of(planned_)) {
    commits_.push_back({.message = message});
  }
  progress_.all = commits_.size();
  progress_.warnings = warnings_of(planned_);
  turns_.add([this] { return begin(); });
}

Result<std::string> Preparation::Work::apply() const {
  if (progress_.stage != Stage::ready || !progress_.problems.empty()) {
    return std::unexpected(Error{Exit::problems, "the commits are not ready to be written"});
  }
  return write_commits(planned_, commits_, progress_.signs);
}

Result<void> Preparation::Work::begin() {
  if (!can_apply(planned_)) {
    return std::unexpected(Error{Exit::problems, "the plan has problems or no commits"});
  }
  const Repo& repo = planned_.repo();
  return hold()
      .and_then([this] { return still_planned(planned_); })
      .and_then([&repo] { return repo.git.run({"var", "GIT_AUTHOR_IDENT"}); })
      .and_then(
          [&repo](const std::string&) { return repo.git.run({"var", "GIT_COMMITTER_IDENT"}); })
      .and_then([&repo](const std::string&) {
        return repo.git.run({"config", "--get", "--default=", "pickygit.check"});
      })
      .and_then([this, &repo](const std::string& command) {
        progress_.command = one_line(command);
        return repo.git.run(
            {"ls-tree", "--full-tree", "--name-only", planned_.changes().tree, ".gitmodules"});
      })
      .and_then([this, &repo](const std::string& submodules) {
        if (progress_.command.empty()) {
          progress_.warnings.emplace_back(
              R"(no build check: git config pickygit.check "<command>")");
        } else if (!submodules.empty()) {
          progress_.warnings.emplace_back(
              "submodules stay empty, so a build that needs them fails");
        }
        return signs_commits(repo);
      })
      .and_then([this, &repo](bool signs) {
        progress_.signs = signs;
        return message_hook(repo, planned_.changes().tree, folder_.file(message_file));
      })
      .transform([this](const GitCommand& hook) { check_titles(hook); });
}

Result<void> Preparation::Work::hold() {
  return folder_.create()
      .and_then([this] {
        return folder_.hold("lock", "another pickygit is preparing to apply; wait for it");
      })
      .transform([this](const Lock& lock) {
        lock_ = lock;
        std::error_code ignored{};
        std::filesystem::remove_all(folder_.path / "logs", ignored);
      });
}

void Preparation::Work::check_titles(const GitCommand& hook) {
  for (const std::size_t at : std::views::iota(std::size_t{}, progress_.all)) {
    turns_.add([this, hook, at] {
      const std::string log = folder_.file("logs/title-" + std::to_string(at + 1) + ".log");
      return folder_.replace(message_file, commits_[at].message).and_then([&] {
        return turns_.run(
            {.args = hook.args, .folder = planned_.folder(), .env = hook.env, .log = log},
            [this, at, log](int code) { return title_checked(at, code, log); });
      });
    });
  }
  turns_.add([this] { return enter(Stage::trees); });
  turns_.add([this] { return write_trees(); });
}

Result<void> Preparation::Work::title_checked(std::size_t commit, int code,
                                              const std::string& log) {
  std::string& message = commits_[commit].message;
  ++progress_.done;
  if (code != 0) {
    progress_.problems.push_back({.commit = commit, .lines = last_lines(code, log), .log = log});
    return {};
  }
  return folder_.read(message_file)
      .and_then([&](const std::string& left) -> Result<std::string> {
        return clean(left) ? left : planned_.repo().git.run({"stripspace"}, left);
      })
      .transform([&](const std::string& stripped) {
        message = stripped;
        if (message.empty()) {
          progress_.problems.push_back(
              {.commit = commit, .lines = {"the message is empty"}, .log = log});
        }
      });
}

Result<void> Preparation::Work::write_trees() {
  return write_drafts(planned_).transform([this](const std::vector<Draft>& drafts) {
    for (std::size_t at = 0; at < drafts.size(); ++at) {
      commits_[at].tree = drafts[at].tree;
    }
    if (!progress_.command.empty()) {
      build(drafts);
    }
    turns_.add([this] {
      return still_planned(planned_).and_then([this] { return enter(Stage::ready); });
    });
  });
}

void Preparation::Work::build(const std::vector<Draft>& drafts) {
  turns_.add([this] {
    builds_.emplace(planned_.repo(), progress_.command);
    return enter(Stage::builds);
  });
  for (std::size_t at = 0; at < drafts.size(); ++at) {
    turns_.add([this, at, draft = drafts[at]] {
      const std::string log = folder_.file("logs/build-" + std::to_string(at + 1) + ".log");
      return builds_->build(
          draft, log, turns_, [this, at, log](std::optional<int> failed) -> Result<void> {
            ++progress_.done;
            if (failed) {
              progress_.problems.push_back(
                  {.commit = at, .build = true, .lines = last_lines(*failed, log), .log = log});
            }
            return {};
          });
    });
  }
  turns_.add([this] { return builds_->close(turns_); });
}

Result<void> Preparation::Work::enter(Stage stage) {
  progress_.stage = stage;
  progress_.done = stage == Stage::ready ? progress_.all : 0;
  return {};
}
}
