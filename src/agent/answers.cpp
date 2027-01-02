#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "agent/answers.hpp"
#include "app/changeset.hpp"
#include "app/session.hpp"
#include "core/diff/diff.hpp"
#include "core/diff/utf8.hpp"
#include "core/json/plan_json.hpp"
#include "core/note/facts.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/title/title.hpp"
namespace pickygit {
namespace {
nlohmann::ordered_json hunk_json(std::span<const ChangedFile> files, std::span<const Slot> slots,
                                 const Piece& piece) {
  const Slot& slot = slots[piece.slot];
  const std::span<const Hunk> all = files[slot.file].diff.hunks;
  std::string text;
  std::uint32_t at = 0;
  std::size_t held = 0;
  std::size_t removed = 0;
  for (const Hunk& hunk : slot.hunk ? all.subspan(*slot.hunk, 1) : all) {
    for (const std::string& line : hunk.lines) {
      const bool changed = line.starts_with('-') || line.starts_with('+');
      if (changed &&
          (piece.lines.empty() || (held < piece.lines.size() && piece.lines[held] == at))) {
        text += (held == 0 ? "" : "\n") + line;
        removed += line.starts_with('-') ? 1U : 0U;
        ++held;
      }
      at += changed ? 1U : 0U;
    }
  }
  return {{"id", id_of(files, slots, piece)},
          {"removed", removed},
          {"added", held - removed},
          {"text", escape_non_utf8(text)}};
}
}

Problems problems_of(const Session& session) {
  const std::vector<ChangedFile>& files = session.changes().files;
  return problems(files, slots_of(files), session.saved().plan, session.changes().links);
}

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

nlohmann::ordered_json commits_json(const Session& session, const Problems& found) {
  const Changeset& changes = session.changes();
  const Plan& planned = session.saved().plan;
  const Counts counts = count(changes.files, planned);
  const std::vector<bool> assets = mechanical(changes.files, planned);
  const std::vector<Slot> slots = slots_of(changes.files);
  const std::vector<std::string> titles = drafts(changes.files, slots, planned, changes.style);
  const std::vector<Facts> noted =
      facts(changes.files, holdings(changes.files, slots, planned), changes.links, found.warnings);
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
    const std::string& note = planned.commits[at].note;
    if (!note.empty()) {
      commit["note"] = note;
    }
    if (noted[at].flag || note.starts_with('!')) {
      commit["flag"] = true;
    }
    if (assets[at]) {
      commit["kind"] = "mechanical";
    }
    commits.push_back(std::move(commit));
  }
  return commits;
}

std::string commit_json(const Session& session, std::uint32_t commit) {
  const Changeset& changes = session.changes();
  const Plan& planned = session.saved().plan;
  const Commit& shown = planned.commits[commit];
  const std::vector<Slot> slots = slots_of(changes.files);
  const Problems found = problems_of(session);
  nlohmann::ordered_json json = {{"schema", 2}, {"plan", session.saved().version}};
  json.update(commits_json(session, found)[commit]);
  json["title_by"] = shown.title.empty() ? "pickygit" : shown.agent_titled ? "agent" : "user";
  json["body"] = shown.body;
  json["comments"] = nlohmann::ordered_json::array();
  for (const Comment& comment : shown.comments) {
    nlohmann::ordered_json& said = json["comments"].emplace_back();
    said["text"] = comment.text;
    if (comment.on) {
      said["on"] = id_of(changes.files, slots, *comment.on);
    }
  }
  json["problems"] = nlohmann::ordered_json::array();
  for (const nlohmann::ordered_json& problem : problems_json(found)) {
    if (problem.value("n", 0U) == commit + 1) {
      json["problems"].push_back(problem);
    }
  }
  const Pieces pieces = pieces_of(planned);
  for (const Piece& piece : pieces.at(Spot{.commit = commit})) {
    json["hunks"].push_back(hunk_json(changes.files, slots, piece));
  }
  return json.dump() + "\n";
}

std::string step_json(const Session& session, const nlohmann::ordered_json& told) {
  const Problems found = problems_of(session);
  nlohmann::ordered_json json = {{"schema", 2}, {"plan", session.saved().version}};
  json.update(told);
  json["problems"] = problems_json(found);
  json["warnings"] = order_json(found.warnings);
  return json.dump() + "\n";
}
}
