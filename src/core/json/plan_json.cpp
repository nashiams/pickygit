#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/edit/edit.hpp"
#include "core/json/log_json.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
struct Reading {
  std::vector<Slot> slots;
  std::map<std::string, std::uint32_t> slot_of;
  std::vector<std::vector<std::optional<Spot>>> places;
};

Reading reading_of(std::span<const ChangedFile> files) {
  Reading reading{.slots = slots_of(files), .slot_of = {}, .places = {}};
  for (const std::uint32_t slot : plan_detail::indexes(reading.slots.size())) {
    reading.slot_of.emplace(id_of(files, reading.slots, Piece{.slot = slot}), slot);
    std::vector<std::optional<Spot>> lines{std::nullopt};
    lines.resize(std::max<std::size_t>(lines.size(), reading.slots[slot].lines));
    reading.places.push_back(std::move(lines));
  }
  return reading;
}

const nlohmann::json& field(const nlohmann::json& object, const std::string& key) {
  static const nlohmann::json none{};
  if (!object.is_object()) {
    return none;
  }
  const auto found = object.find(key);
  return found == object.end() ? none : *found;
}

bool place(Reading& reading, const std::string& id, const Spot& spot) {
  std::optional<Piece> piece = piece_named(reading.slots, reading.slot_of, id);
  if (!piece) {
    return false;
  }
  std::vector<std::optional<Spot>>& places = reading.places[piece->slot];
  if (piece->lines.empty()) {
    piece->lines.resize(places.size());
    std::iota(piece->lines.begin(), piece->lines.end(), std::uint32_t{});
  }
  for (const std::uint32_t line : piece->lines) {
    if (places[line]) {
      return false;
    }
    places[line] = spot;
  }
  return true;
}

bool place_all(Reading& reading, const nlohmann::json& ids, const Spot& spot) {
  if (!ids.is_array()) {
    return false;
  }
  for (const nlohmann::json& id : ids) {
    if (!id.is_string() || !place(reading, id.get<std::string>(), spot)) {
      return false;
    }
  }
  return true;
}

bool settle(Plan& planned, std::span<const std::vector<std::optional<Spot>>> places) {
  for (const std::uint32_t slot : plan_detail::indexes(places.size())) {
    std::vector<Spot> lines;
    for (const std::optional<Spot>& spot : places[slot]) {
      if (!spot) {
        return false;
      }
      lines.push_back(*spot);
    }
    if (std::ranges::adjacent_find(lines, std::ranges::not_equal_to{}) == lines.end()) {
      lines.resize(1);
    }
    planned.spots.push_back(std::move(lines));
  }
  return true;
}

bool read_text(std::string& into, const nlohmann::json& text) {
  if (text.is_string()) {
    into = text.get<std::string>();
  }
  return text.is_string() || text.is_null();
}

bool read_comments(std::vector<Comment>& into, const nlohmann::json& comments,
                   const Reading& reading) {
  if (!comments.is_array()) {
    return comments.is_null();
  }
  for (const nlohmann::json& comment : comments) {
    const nlohmann::json& text = field(comment, "text");
    const nlohmann::json& on = field(comment, "on");
    std::optional<Piece> line;
    if (on.is_string()) {
      line = piece_named(reading.slots, reading.slot_of, on.get<std::string>());
    }
    if (!text.is_string() || on.is_null() == line.has_value() ||
        (line && line->lines.size() != 1)) {
      return false;
    }
    into.push_back(Comment{.text = text.get<std::string>(), .on = std::move(line)});
  }
  return true;
}

std::optional<Commit> read_commit(const Reading& reading, const nlohmann::json& json) {
  const nlohmann::json& reviewed = field(json, "reviewed");
  Commit commit{.reviewed = reviewed == true};
  if (!read_text(commit.title, field(json, "title")) ||
      !read_text(commit.body, field(json, "body")) ||
      !read_text(commit.note, field(json, "note")) ||
      !read_comments(commit.comments, field(json, "comments"), reading) ||
      !(reviewed.is_null() || reviewed.is_boolean())) {
    return std::nullopt;
  }
  return commit;
}

nlohmann::ordered_json write_commit(std::span<const ChangedFile> files, std::span<const Slot> slots,
                                    const Commit& commit, nlohmann::ordered_json json) {
  if (!commit.title.empty()) {
    json["title"] = commit.title;
  }
  if (!commit.body.empty()) {
    json["body"] = commit.body;
  }
  if (!commit.note.empty()) {
    json["note"] = commit.note;
  }
  for (const Comment& comment : commit.comments) {
    nlohmann::ordered_json entry = {{"text", comment.text}};
    if (comment.on) {
      entry["on"] = id_of(files, slots, *comment.on);
    }
    json["comments"].push_back(entry);
  }
  if (commit.reviewed) {
    json["reviewed"] = true;
  }
  return json;
}

using Json = nlohmann::ordered_json;
constexpr std::array<std::string_view, 3> moves{"move", "unplace", "leave_out"};

struct Words {
  std::span<const ChangedFile> files;
  std::vector<Slot> slots;

  [[nodiscard]] Json said(std::string_view kind, std::uint32_t commit) const {
    return {{"edit", std::string(kind)}, {"n", commit + 1}};
  }
  [[nodiscard]] Json said(std::string_view kind, std::uint32_t commit,
                          const std::vector<Piece>& pieces) const {
    Json json = said(kind, commit);
    for (const Piece& piece : pieces) {
      json["hunks"].push_back(id_of(files, slots, piece));
    }
    return json;
  }
  Json operator()(const Move& move) const {
    Json json = said(moves[static_cast<std::size_t>(move.to.held)], move.to.commit, move.pieces);
    if (move.to.held != Held::commit) {
      json.erase("n");
    }
    return json;
  }
  Json operator()(const MoveToNew& move) const {
    return said("move_to_new", move.below, move.pieces);
  }
  Json operator()(const Squash& squash) const {
    return said(squash.keep_lower ? "fixup" : "squash", squash.commit);
  }
  Json operator()(const Swap& swap) const { return said("swap", swap.lower); }
  Json operator()(const Reword& reword) const {
    return write_commit(files, slots, Commit{.title = reword.title, .body = reword.body},
                        said("reword", reword.commit));
  }
  Json operator()(const SetNote& note) const {
    return write_commit(files, slots, Commit{.note = note.note}, said("note", note.commit));
  }
  Json operator()(const AddComment& add) const {
    return write_commit(files, slots, Commit{.comments = {add.comment}},
                        said("comment", add.commit));
  }
  Json operator()(const MarkReviewed& mark) const {
    return write_commit(files, slots, Commit{.reviewed = mark.reviewed},
                        said("review", mark.commit));
  }
  Json operator()(const Edit& edit) const { return std::visit(*this, edit); }
  Json operator()(Undo) const { return {{"edit", "undo"}}; }
  Json operator()(Redo) const { return {{"edit", "redo"}}; }
};

std::optional<std::vector<Piece>> pieces_named(const Reading& reading, const nlohmann::json& ids) {
  if (!ids.is_array()) {
    return std::nullopt;
  }
  std::vector<Piece> pieces;
  for (const nlohmann::json& id : ids) {
    std::optional<Piece> piece =
        id.is_string() ? piece_named(reading.slots, reading.slot_of, id.get<std::string>())
                       : std::nullopt;
    if (!piece) {
      return std::nullopt;
    }
    pieces.push_back(*std::move(piece));
  }
  return pieces;
}

std::optional<Step> step_of(const Reading& reading, const nlohmann::json& line) {
  const nlohmann::json& kind = field(line, "edit");
  const nlohmann::json& n = field(line, "n");
  const std::uint32_t commit = (n.is_number_unsigned() ? n.get<std::uint32_t>() : 0U) - 1U;
  const std::optional<Commit> read = read_commit(reading, line);
  const Commit fields = read.value_or(Commit{});
  const std::optional<std::vector<Piece>> pieces = pieces_named(reading, field(line, "hunks"));
  if (!read) {
    return std::nullopt;
  }
  const auto held =
      std::ranges::find(moves, kind.is_string() ? kind.get<std::string>() : std::string{});
  if (held != moves.end() || kind == "move_to_new") {
    if (!pieces) {
      return std::nullopt;
    }
    if (held == moves.end()) {
      return Edit{MoveToNew{.pieces = *pieces, .below = commit}};
    }
    const auto to = static_cast<Held>(std::distance(moves.begin(), held));
    return Edit{
        Move{.pieces = *pieces, .to = Spot{.held = to, .commit = to == Held::commit ? commit : 0}}};
  }
  if (kind == "squash" || kind == "fixup") {
    return Edit{Squash{.commit = commit, .keep_lower = kind == "fixup"}};
  }
  if (kind == "swap") {
    return Edit{Swap{.lower = commit}};
  }
  if (kind == "reword") {
    return Edit{Reword{.commit = commit, .title = fields.title, .body = fields.body}};
  }
  if (kind == "note") {
    return Edit{SetNote{.commit = commit, .note = fields.note}};
  }
  if (kind == "comment") {
    if (fields.comments.size() != 1) {
      return std::nullopt;
    }
    return Edit{AddComment{.commit = commit, .comment = fields.comments[0]}};
  }
  if (kind == "review") {
    return Edit{MarkReviewed{.commit = commit, .reviewed = fields.reviewed}};
  }
  if (kind == "undo") {
    return Undo{};
  }
  if (kind == "redo") {
    return Redo{};
  }
  return std::nullopt;
}
}

std::string write_plan_json(std::span<const ChangedFile> files, const SavedPlan& saved) {
  const std::vector<Slot> slots = slots_of(files);
  const Pieces pieces = pieces_of(saved.plan);
  const auto ids_in = [&](const Spot& spot) {
    nlohmann::ordered_json ids = nlohmann::ordered_json::array();
    if (const auto held = pieces.find(spot); held != pieces.end()) {
      for (const Piece& piece : held->second) {
        ids.push_back(id_of(files, slots, piece));
      }
    }
    return ids;
  };
  nlohmann::ordered_json commits = nlohmann::ordered_json::array();
  for (const std::uint32_t at : plan_detail::indexes(saved.plan.commits.size())) {
    commits.push_back(write_commit(files, slots, saved.plan.commits[at],
                                   {{"hunks", ids_in(Spot{.held = Held::commit, .commit = at})}}));
  }
  const nlohmann::ordered_json json = {{"schema", 2},
                                       {"base", saved.base},
                                       {"tree", saved.tree},
                                       {"version", saved.version},
                                       {"commits", commits},
                                       {"unplaced", ids_in(Spot{.held = Held::unplaced})},
                                       {"left_out", ids_in(Spot{.held = Held::left_out})}};
  return json.dump() + "\n";
}

std::optional<SavedPlan> read_plan_json(std::string_view text, std::span<const ChangedFile> files) {
  const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
  const nlohmann::json& base = field(json, "base");
  const nlohmann::json& tree = field(json, "tree");
  const nlohmann::json& version = field(json, "version");
  const nlohmann::json& commits = field(json, "commits");
  if (field(json, "schema") != 2 || !base.is_string() || !tree.is_string() ||
      !version.is_number_unsigned() || !commits.is_array()) {
    return std::nullopt;
  }
  Reading reading = reading_of(files);
  SavedPlan saved{.base = base.get<std::string>(),
                  .tree = tree.get<std::string>(),
                  .version = version.get<std::uint64_t>(),
                  .plan = {}};
  for (const nlohmann::json& each : commits) {
    const nlohmann::json& hunks = field(each, "hunks");
    const auto number = static_cast<std::uint32_t>(saved.plan.commits.size());
    std::optional<Commit> commit = read_commit(reading, each);
    if (!commit || hunks.empty() ||
        !place_all(reading, hunks, Spot{.held = Held::commit, .commit = number})) {
      return std::nullopt;
    }
    saved.plan.commits.push_back(*std::move(commit));
  }
  if (!place_all(reading, field(json, "unplaced"), Spot{.held = Held::unplaced}) ||
      !place_all(reading, field(json, "left_out"), Spot{.held = Held::left_out}) ||
      !settle(saved.plan, reading.places)) {
    return std::nullopt;
  }
  return saved;
}

std::string log_line(std::span<const ChangedFile> files, std::uint64_t version, const Step& step) {
  Json line = {{"who", "user"}, {"before", version}, {"after", version + 1}};
  line.update(std::visit(Words{.files = files, .slots = slots_of(files)}, step));
  return line.dump() + "\n";
}

std::optional<Log> read_log(std::string_view text, std::span<const ChangedFile> files) {
  const std::size_t first = text.find('\n');
  const std::optional<SavedPlan> start =
      first == text.npos ? std::nullopt : read_plan_json(text.substr(0, first), files);
  if (!start) {
    return std::nullopt;
  }
  const Reading reading = reading_of(files);
  Log log{.history = History{.now = *start, .start = start->plan, .done = {}, .undone = {}},
          .good = first + 1};
  for (const auto part : std::views::split(text.substr(log.good), '\n')) {
    const std::string_view line(part.begin(), part.end());
    const std::optional<Step> step =
        log.good + line.size() < text.size()
            ? step_of(reading, nlohmann::json::parse(line, nullptr, false))
            : std::nullopt;
    if (!step || !record(log.history, *step)) {
      break;
    }
    log.good += line.size() + 1;
  }
  log.history.now.plan = replayed(reading.slots, log.history.start, log.history.done);
  return log;
}

std::optional<std::array<std::string, 2>> log_start(std::string_view text) {
  const nlohmann::json json =
      nlohmann::json::parse(text.substr(0, text.find('\n')), nullptr, false);
  const nlohmann::json& base = field(json, "base");
  const nlohmann::json& tree = field(json, "tree");
  if (!base.is_string() || !tree.is_string()) {
    return std::nullopt;
  }
  return std::array{base.get<std::string>(), tree.get<std::string>()};
}
}
