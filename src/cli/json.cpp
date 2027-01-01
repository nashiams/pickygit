#include <cstddef>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "app/changeset.hpp"
#include "apply/preparation.hpp"
#include "core/diff/utf8.hpp"
#include "core/json/plan_json.hpp"
#include "core/note/facts.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/title/title.hpp"
#include "json.hpp"
namespace pickygit {
namespace {
nlohmann::ordered_json order_json(std::span<const OutOfOrder> broken) {
  nlohmann::ordered_json listed = nlohmann::ordered_json::array();
  for (const OutOfOrder& order : broken) {
    listed.push_back({{"n", order.n}, {"kind", "order"}, {"needs", order.needs}});
  }
  return listed;
}

nlohmann::ordered_json problems_json(const Problems& found) {
  nlohmann::ordered_json listed = order_json(found.order);
  for (const std::string& hunk : found.unplaced) {
    listed.push_back({{"kind", "unplaced"}, {"hunk", hunk}});
  }
  for (const NeedsLeftOut& left : found.left_out) {
    listed.push_back({{"n", left.n}, {"kind", "left_out"}, {"hunk", left.hunk}});
  }
  return listed;
}

nlohmann::ordered_json commits_json(const Changeset& changes, const Plan& planned,
                                    const Counts& counts, const Problems& found) {
  const std::vector<bool> assets = mechanical(changes.files, planned);
  const std::vector<std::vector<Holding>> held =
      holdings(changes.files, slots_of(changes.files), planned);
  const std::vector<std::string> titles = drafts(changes.files, held, changes.style);
  const std::vector<Facts> noted = facts(changes.files, held, changes.links, found.warnings);
  nlohmann::ordered_json commits = nlohmann::ordered_json::array();
  for (std::size_t at = 0; at < counts.commits.size(); ++at) {
    const std::string& title = planned.commits[at].title;
    nlohmann::ordered_json commit = {{"n", at + 1}, {"title", title.empty() ? titles[at] : title}};
    if (title.empty()) {
      commit["draft"] = true;
    }
    commit["files"] = counts.commits[at].files;
    commit["lines"] = counts.commits[at].lines;
    commit["facts"] = noted[at].lines;
    if (noted[at].flag) {
      commit["flag"] = true;
    }
    if (assets[at]) {
      commit["kind"] = "mechanical";
    }
    commits.push_back(std::move(commit));
  }
  return commits;
}
}

std::string plan_json(const Changeset& changes, const SavedPlan& saved, const Problems& found) {
  const Counts counts = count(changes.files, saved.plan);
  nlohmann::ordered_json branch = nullptr;
  if (changes.branch) {
    branch = escape_non_utf8(*changes.branch);
  }
  const nlohmann::ordered_json json = {
      {"schema", 2},
      {"plan", saved.version},
      {"branch", branch},
      {"base", saved.base},
      {"files", counts.total.files},
      {"lines", counts.total.lines},
      {"binary", {{"files", counts.binary_files}, {"bytes", counts.binary_bytes}}},
      {"problems", problems_json(found)},
      {"warnings", order_json(found.warnings)},
      {"left_out", found.left_out_ids},
      {"commits", commits_json(changes, saved.plan, counts, found)}};
  return json.dump() + "\n";
}

std::string dry_run_json(const Problems& found, const Progress& run) {
  nlohmann::ordered_json listed = problems_json(found);
  if (run.all == 0) {
    listed.push_back(nlohmann::ordered_json::object({{"kind", "no_commits"}}));
  }
  std::size_t failed = 0;
  for (const Refusal& refusal : run.problems) {
    failed += static_cast<std::size_t>(refusal.build);
    listed.push_back({{"n", refusal.commit + 1},
                      {"kind", refusal.build ? "build" : "hook"},
                      {"lines", refusal.lines},
                      {"log", escape_non_utf8(refusal.log)}});
  }
  nlohmann::ordered_json check = nullptr;
  if (!run.command.empty()) {
    check = {
        {"cmd", escape_non_utf8(run.command)}, {"passed", run.all - failed}, {"failed", failed}};
  }
  const nlohmann::ordered_json json = {
      {"schema", 2},
      {"dry_run", true},
      {"writes", run.all},
      {"tree_matches", run.stage == Stage::ready ? nlohmann::ordered_json(true) : nullptr},
      {"problems", listed},
      {"warnings", order_json(found.warnings)},
      {"check", check},
      {"next", "a person applies it from the terminal UI"}};
  return json.dump() + "\n";
}
}
