#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>

#include "app/changeset.hpp"
#include "app/folder.hpp"
#include "app/session.hpp"
#include "core/apply/steps.hpp"
#include "core/diff/diff.hpp"
#include "core/json/plan_json.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/title/title.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
#include "planned.hpp"
namespace pickygit {
namespace {
std::vector<Slot> slots_in(const Session& planned) { return slots_of(planned.changes().files); }

Result<std::map<std::uint32_t, BothTexts>> texts_of(const Session& planned,
                                                    const std::vector<std::uint32_t>& split) {
  const Changeset& changes = planned.changes();
  std::vector<FileDiff> files{};
  for (const std::uint32_t file : split) {
    files.push_back(changes.files[file].diff);
  }
  return read_files(planned.repo(), Uncommitted{.base = changes.base, .tree = changes.tree}, files)
      .transform([&split](const std::vector<FileText>& read) {
        std::map<std::uint32_t, BothTexts> texts{};
        for (std::size_t at = 0; at < split.size(); ++at) {
          texts[split[at]] = {.old_text = read[at].old_text, .new_text = read[at].new_text};
        }
        return texts;
      });
}
}

bool can_apply(const Session& planned) {
  const std::vector<ChangedFile>& files = planned.changes().files;
  const Plan& plan = planned.saved().plan;
  const Problems found = problems(files, slots_in(planned), plan, links_of(files));
  return !plan.commits.empty() && found == Problems{.left_out_ids = found.left_out_ids};
}

std::vector<std::string> messages_of(const Session& planned) {
  const Changeset& changes = planned.changes();
  const Plan& plan = planned.saved().plan;
  std::vector<std::string> messages =
      drafts(changes.files, holdings(changes.files, slots_in(planned), plan), changes.style);
  for (std::size_t at = 0; at < messages.size(); ++at) {
    const Commit& commit = plan.commits[at];
    messages[at] = (commit.title.empty() ? messages[at] : commit.title) +
                   (commit.body.empty() ? "" : "\n\n" + commit.body) + "\n";
  }
  return messages;
}

std::vector<std::string> warnings_of(const Session& planned) {
  const Plan& plan = planned.saved().plan;
  const auto untitled = std::ranges::count_if(
      plan.commits, [](const Commit& commit) { return commit.title.empty(); });
  const std::size_t left =
      files_in(slots_in(planned), pieces_of(plan)[Spot{.held = Held::left_out}]).size();
  std::vector<std::string> warnings{};
  if (!planned.changes().branch) {
    warnings.emplace_back("HEAD is detached: the commits go on no branch");
  }
  if (untitled != 0) {
    warnings.push_back("draft titles left: " + std::to_string(untitled));
  }
  if (left != 0) {
    warnings.push_back("files left out, whole or in part: " + std::to_string(left));
  }
  return warnings;
}

Result<void> still_planned(const Session& planned) {
  const Changeset& then = planned.changes();
  if (saved_folder(planned.repo()).read("plan.json") !=
      write_plan_json(then.files, slots_in(planned), planned.saved())) {
    return std::unexpected(Error{Exit::repo_changed, "the plan changed in another pickygit"});
  }
  return find_repo(planned.repo().git)
      .and_then(read_change)
      .and_then([&then](const Uncommitted& now) -> Result<void> {
        if (now.base == then.base && now.tree == then.tree && now.branch == then.branch) {
          return {};
        }
        return std::unexpected(
            Error{Exit::repo_changed, "the repo changed since the plan; run pickygit again"});
      });
}

Result<std::vector<Draft>> write_drafts(const Session& planned) {
  const Changeset& changes = planned.changes();
  const Plan& plan = planned.saved().plan;
  const std::vector<Slot> slots = slots_in(planned);
  return texts_of(planned, split_files(slots, plan))
      .and_then([&](const std::map<std::uint32_t, BothTexts>& texts) -> Result<std::vector<Draft>> {
        const TreeSteps made = tree_steps(changes.files, slots, plan, texts);
        if (!made.cannot_split.empty()) {
          return std::unexpected(
              Error{Exit::bug, "cannot split " + made.cannot_split + " as planned"});
        }
        return write_trees(planned.repo(),
                           changes.unborn ? std::nullopt : std::optional(changes.base), made.steps);
      })
      .and_then([&](std::vector<Draft> written) {
        return planned.repo()
            .git
            .run({"diff-tree", "-r", "--name-only", "--ignore-submodules=none", written.back().tree,
                  changes.tree})
            .and_then([&](const std::string& names) -> Result<std::vector<Draft>> {
              if (!names.empty()) {
                return std::unexpected(
                    Error{Exit::bug, "the planned commits do not give your files"});
              }
              written.resize(plan.commits.size());
              return written;
            });
      });
}
}
