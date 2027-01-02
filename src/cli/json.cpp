#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>

#include "agent/answers.hpp"
#include "app/changeset.hpp"
#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "core/diff/utf8.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "json.hpp"
namespace pickygit {
std::string plan_json(const Session& session, const Problems& found) {
  const Changeset& changes = session.changes();
  const SavedPlan& saved = session.saved();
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
      {"commits", commits_json(session, found)}};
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
