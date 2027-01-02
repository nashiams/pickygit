#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "agent/answers.hpp"
#include "agent/commands.hpp"
#include "app/changeset.hpp"
#include "app/folder.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/diff/utf8.hpp"
#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
namespace {
using Json = nlohmann::ordered_json;

std::unexpected<Error> refusal(const std::string& why) {
  return std::unexpected(Error{Exit::usage, why});
}

Result<std::vector<Piece>> pieces_called(std::span<const ChangedFile> files,
                                         std::span<const Slot> slots,
                                         std::span<const std::string> ids) {
  std::map<std::string, std::uint32_t> slot_of;
  for (const std::uint32_t slot : plan_detail::indexes(slots.size())) {
    slot_of.emplace(id_of(files, slots, Piece{.slot = slot}), slot);
  }
  std::vector<Piece> pieces;
  for (const std::string& id : ids) {
    std::optional<Piece> piece = piece_named(slots, slot_of, id);
    if (!piece) {
      return refusal("the plan has no hunk " + Json(id).dump());
    }
    pieces.push_back(std::move(*piece));
  }
  return pieces;
}

Result<std::string> taken(Session& session, const Step& step, Json told, bool renumbers = false) {
  const std::size_t commits = session.saved().plan.commits.size();
  return session.take(step, true, renumbers).transform([&] {
    if (renumbers || session.saved().plan.commits.size() != commits) {
      told["renumbered"] = true;
    }
    return step_json(session, told);
  });
}

bool titled_by_person(const Commit& commit) {
  return !commit.title.empty() && !commit.agent_titled;
}

Spot spot_of(const Plan& planned, const Piece& piece) {
  const std::vector<Spot>& lines = planned.spots[piece.slot];
  return lines[lines.size() > 1 && !piece.lines.empty() ? piece.lines[0] : 0];
}

Result<std::string> move_hunks(Session& session, const AgentCommand& command) {
  const std::vector<ChangedFile>& files = session.changes().files;
  const std::vector<Slot> slots = slots_of(files);
  const Result<std::vector<Piece>> pieces = pieces_called(files, slots, command.words);
  if (!pieces) {
    return std::unexpected(pieces.error());
  }
  const Plan& before = session.saved().plan;
  const Spot to = command.fresh ? Spot{.held = Held::left_out} : Spot{.commit = command.n - 1};
  Plan rest = before;
  move_pieces(slots, rest, *pieces, to);
  const Pieces held = pieces_of(rest);
  for (const std::uint32_t at : plan_detail::indexes(rest.commits.size())) {
    const Commit& commit = rest.commits[at];
    const bool persons = titled_by_person(commit) || !commit.comments.empty();
    if (persons && held.at(Spot{.commit = at}).empty()) {
      return refusal("a person wrote on commit " + std::to_string(at + 1) +
                     ", so it keeps its last hunk");
    }
  }
  const Piece& first = pieces->front();
  const Spot from = spot_of(before, first);
  const auto top = static_cast<std::uint32_t>(before.commits.size());
  const std::uint32_t below = from.held == Held::commit ? from.commit : top;
  const Edit move = command.fresh ? Edit{MoveToNew{.pieces = *pieces, .below = below}}
                                  : Edit{Move{.pieces = *pieces, .to = to}};
  const Plan after = replayed(slots, before, std::vector<Edit>{move});
  const Spot now = spot_of(after, first);
  return taken(session, move, {{"moved", command.words}, {"to", now.commit + 1}},
               command.fresh && after != before);
}

Result<std::string> reword(Session& session, const AgentCommand& command) {
  const std::string& title = command.words[0];
  const Commit& commit = session.saved().plan.commits[command.n - 1];
  if (title.find_first_not_of(" \t") == title.npos || title.find_first_of("\r\n") != title.npos) {
    return refusal("a title is one line and not empty");
  }
  if (titled_by_person(commit)) {
    return refusal("a person wrote the title of commit " + std::to_string(command.n) +
                   ", so it stays");
  }
  const Reword words{.commit = command.n - 1,
                     .title = title,
                     .body = command.words.size() > 1 ? command.words[1] : commit.body,
                     .agent = true};
  return taken(session, Edit{words}, Json::object({{"n", command.n}}));
}

Result<std::string> take_back(Session& session) {
  std::vector<Json> steps;
  std::size_t done{};
  bool agents{};
  for (const auto part : std::views::split(session.log(), '\n') | std::views::drop(1)) {
    Json step = Json::parse(part.begin(), part.end(), nullptr, false);
    if (!step.is_object()) {
      break;
    }
    agents = step["who"] == "agent";
    if (step["edit"] == "undo") {
      --done;
    } else if (step["edit"] == "redo") {
      ++done;
    } else {
      steps.resize(done);
      steps.push_back(std::move(step));
      ++done;
    }
  }
  if (done == 0) {
    return refusal("there is nothing to undo");
  }
  Json& last = steps[done - 1];
  if (!agents || last["who"] != "agent") {
    return refusal("a person made the last step, so it stays");
  }
  for (const std::string key : {"who", "before", "after"}) {
    last.erase(key);
  }
  return taken(session, Undo{}, Json::object({{"undone", last}}), last["edit"] == "move_to_new");
}

Result<void> last_shown(const Session& session) {
  const SavedFolder folder = saved_folder(session.repo());
  return folder.locked([&]() -> Result<void> {
    if (folder.read("seen") == snapshot(session.changes(), session.saved())) {
      return {};
    }
    return refusal("the plan is not the one last shown; run `pickygit show` first");
  });
}
}

std::optional<AgentCommand> command_of(std::span<const std::string> args) {
  const std::size_t size = args.size();
  const std::string verb = args.empty() ? std::string() : args[0];
  if (verb == "undo" && size == 1) {
    return AgentCommand{.verb = verb};
  }
  const bool moves = verb == "move" && size >= 4 && args[size - 2] == "--to";
  if (!moves && !(verb == "show" && size == 2) && !(verb == "note" && size == 3) &&
      !(verb == "msg" && (size == 3 || size == 4))) {
    return std::nullopt;
  }
  const std::span<const std::string> words = moves ? args.subspan(1, size - 3) : args.subspan(2);
  const bool fresh = moves && args[size - 1] == "new";
  const std::optional<std::uint32_t> n = fresh ? 0U : to_number(moves ? args[size - 1] : args[1]);
  return n.transform([&](std::uint32_t at) {
    return AgentCommand{
        .verb = verb, .n = at, .fresh = fresh, .words = {words.begin(), words.end()}};
  });
}

Result<void> looked(const Session& session) {
  const SavedFolder folder = saved_folder(session.repo());
  return folder.locked(
      [&] { return folder.replace("seen", snapshot(session.changes(), session.saved())); });
}

Result<std::string> run_command(Session& session, const AgentCommand& command) {
  const Result<void> known = command.verb == "show" ? Result<void>() : last_shown(session);
  if (!known) {
    return std::unexpected(known.error());
  }
  if (command.verb == "undo") {
    return take_back(session);
  }
  const std::size_t commits = session.saved().plan.commits.size();
  if (!command.fresh && (command.n == 0 || command.n > commits)) {
    return refusal("there is no commit " + std::to_string(command.n) + ", the plan has " +
                   std::to_string(commits));
  }
  const std::optional<std::string> bad = first_non_utf8(command.words);
  if (bad) {
    return refusal("the text is not UTF-8: " + *bad);
  }
  if (command.verb == "show") {
    return commit_json(session, command.n - 1);
  }
  if (command.verb == "move") {
    return move_hunks(session, command);
  }
  if (command.verb == "msg") {
    return reword(session, command);
  }
  const SetNote note{.commit = command.n - 1, .note = command.words[0]};
  return taken(session, Edit{note}, Json::object({{"n", command.n}}));
}
}
