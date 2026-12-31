#include <cstddef>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

#include "app/changeset.hpp"
#include "app/editor.hpp"
#include "app/session.hpp"
#include "cli/cli.hpp"
#include "core/base.hpp"
#include "core/diff/utf8.hpp"
#include "core/json/plan_json.hpp"
#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/title/title.hpp"
#include "core/version.hpp"
#include "screen.hpp"
#include "terminal.hpp"

namespace pickygit {
namespace {
int usage() {
  std::cerr << "usage: pickygit [--version]\n";
  return static_cast<int>(Exit::usage);
}

int refused(const Error& error) {
  std::cerr << "pickygit: " << error.message << '\n';
  return static_cast<int>(error.exit);
}

int to_stdout(const std::string& text) {
  std::cout << text << std::flush;
  if (!std::cout) {
    std::cerr << "pickygit: cannot write to stdout\n";
    return static_cast<int>(Exit::problems);
  }
  return static_cast<int>(Exit::ok);
}

nlohmann::ordered_json problems_json(const Problems& found) {
  nlohmann::ordered_json listed = nlohmann::ordered_json::array();
  for (const OutOfOrder& order : found.order) {
    listed.push_back({{"n", order.n}, {"kind", "order"}, {"needs", order.needs}});
  }
  for (const std::string& hunk : found.unplaced) {
    listed.push_back({{"kind", "unplaced"}, {"hunk", hunk}});
  }
  for (const NeedsLeftOut& left : found.left_out) {
    listed.push_back({{"n", left.n}, {"kind", "left_out"}, {"hunk", left.hunk}});
  }
  return listed;
}

nlohmann::ordered_json commits_json(const Changeset& changes, const Plan& planned,
                                    const Counts& counts, const Links& links) {
  const std::vector<bool> assets = mechanical(changes.files, planned);
  const std::vector<std::vector<Holding>> held =
      holdings(changes.files, slots_of(changes.files), planned);
  const std::vector<std::string> titles = drafts(changes.files, held, changes.style);
  const std::vector<Facts> noted = facts(changes.files, held, links);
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

std::string plan_json(const Changeset& changes, const SavedPlan& saved, const Problems& found,
                      const Links& links) {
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
      {"left_out", found.left_out_ids},
      {"commits", commits_json(changes, saved.plan, counts, links)}};
  return json.dump() + "\n";
}
}

int run_cli(const std::vector<std::string>& args) {
  if (args.size() == 2 && args[1] == "--version") {
    return to_stdout("pickygit " + std::string(version()) + "\n");
  }
  if (args.size() != 1) {
    return usage();
  }
  Result<Session> session = Session::open(".");
  if (!session) {
    return refused(session.error());
  }
  if (in_a_terminal() && !dumb_terminal()) {
    const Result<int> ended = open_screen(std::move(*session));
    return ended ? *ended : refused(ended.error());
  }
  const std::vector<ChangedFile>& files = session->changes().files;
  const Links links = links_of(files);
  const Problems found = problems(files, slots_of(files), session->saved().plan, links);
  const int written = to_stdout(plan_json(session->changes(), session->saved(), found, links));
  return found == Problems{.left_out_ids = found.left_out_ids} ? written
                                                               : static_cast<int>(Exit::problems);
}
}
