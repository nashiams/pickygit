#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
const nlohmann::json& field(const nlohmann::json& object, const std::string& key) {
  static const nlohmann::json none{};
  if (!object.is_object()) {
    return none;
  }
  const auto found = object.find(key);
  return found == object.end() ? none : *found;
}
}

std::string write_plan_json(std::span<const ChangedFile> files, const SavedPlan& saved) {
  const std::vector<Slot> slots = slots_of(files);
  const std::vector<bool> assets = mechanical(files, saved.plan);
  Pieces pieces = pieces_of(saved.plan);
  nlohmann::ordered_json commits = nlohmann::ordered_json::array();
  for (const std::uint32_t at : plan_detail::indexes(saved.plan.commits.size())) {
    nlohmann::ordered_json hunks = nlohmann::ordered_json::array();
    for (const Piece& piece : pieces[Spot{.held = Held::commit, .commit = at}]) {
      hunks.push_back(id_of(files, slots, piece));
    }
    nlohmann::ordered_json entry = {{"hunks", hunks}};
    if (assets[at]) {
      entry["kind"] = "mechanical";
    }
    commits.push_back(entry);
  }
  const nlohmann::ordered_json json = {
      {"schema", 1}, {"base", saved.base}, {"tree", saved.tree}, {"commits", commits}};
  return json.dump() + "\n";
}

std::optional<SavedPlan> read_plan_json(std::string_view text, std::span<const ChangedFile> files) {
  const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
  const nlohmann::json& base = field(json, "base");
  const nlohmann::json& tree = field(json, "tree");
  const nlohmann::json& commits = field(json, "commits");
  if (field(json, "schema") != 1 || !base.is_string() || !tree.is_string() || !commits.is_array()) {
    return std::nullopt;
  }
  const std::vector<Slot> slots = slots_of(files);
  std::map<std::string, std::uint32_t> left;
  for (const std::uint32_t slot : plan_detail::indexes(slots.size())) {
    left.emplace(id_of(files, slots, Piece{.slot = slot}), slot);
  }
  SavedPlan saved{.base = base.get<std::string>(), .tree = tree.get<std::string>(), .plan = {}};
  saved.plan.spots.resize(slots.size());
  for (const nlohmann::json& commit : commits) {
    const nlohmann::json& hunks = field(commit, "hunks");
    const nlohmann::json& kind = field(commit, "kind");
    if (!hunks.is_array() || hunks.empty() || !(kind.is_null() || kind == "mechanical")) {
      return std::nullopt;
    }
    const auto number = static_cast<std::uint32_t>(saved.plan.commits.size());
    saved.plan.commits.emplace_back();
    for (const nlohmann::json& id : hunks) {
      const auto slot = id.is_string() ? left.find(id.get<std::string>()) : left.end();
      if (slot == left.end()) {
        return std::nullopt;
      }
      saved.plan.spots[slot->second] = Spot{.held = Held::commit, .commit = number};
      left.erase(slot);
    }
  }
  if (!left.empty()) {
    return std::nullopt;
  }
  return saved;
}
}
