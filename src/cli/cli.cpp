#include <cstddef>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

#include "app/editor.hpp"
#include "app/plan.hpp"
#include "app/session.hpp"
#include "cli/cli.hpp"
#include "core/base.hpp"
#include "core/diff/utf8.hpp"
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

nlohmann::ordered_json commits_json(const Planned& planned, const Counts& counts,
                                    const Links& links) {
  const std::vector<bool> assets = mechanical(planned.files, planned.plan);
  const std::vector<std::vector<Holding>> held =
      holdings(planned.files, slots_of(planned.files), planned.plan);
  const std::vector<std::string> titles = drafts(planned.files, held, planned.style);
  const std::vector<Facts> noted = facts(planned.files, held, links);
  nlohmann::ordered_json commits = nlohmann::ordered_json::array();
  for (std::size_t at = 0; at < counts.commits.size(); ++at) {
    const std::string& title = planned.plan.commits[at].title;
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

std::string plan_json(const Planned& planned, const Problems& found, const Links& links) {
  const Counts counts = count(planned.files, planned.plan);
  nlohmann::ordered_json branch = nullptr;
  if (planned.branch) {
    branch = escape_non_utf8(*planned.branch);
  }
  const nlohmann::ordered_json json = {
      {"schema", 2},
      {"plan", planned.version},
      {"branch", branch},
      {"base", planned.base},
      {"files", counts.total.files},
      {"lines", counts.total.lines},
      {"binary", {{"files", counts.binary_files}, {"bytes", counts.binary_bytes}}},
      {"problems", problems_json(found)},
      {"left_out", found.left_out_ids},
      {"commits", commits_json(planned, counts, links)}};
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
  if (in_a_terminal() && !dumb_terminal()) {
    const Result<int> shown =
        open_session(".").and_then([](Session session) { return open_screen(std::move(session)); });
    return shown ? *shown : refused(shown.error());
  }
  const Result<Planned> planned = plan_uncommitted(".");
  if (!planned) {
    return refused(planned.error());
  }
  const Links links = links_of(planned->files);
  const Problems found = problems(planned->files, slots_of(planned->files), planned->plan, links);
  const int written = to_stdout(plan_json(*planned, found, links));
  return found == Problems{.left_out_ids = found.left_out_ids} ? written
                                                               : static_cast<int>(Exit::problems);
}
}
