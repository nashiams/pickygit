#include <algorithm>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
struct Slot {
  std::string id;
  std::uint32_t file;
  std::optional<std::uint32_t> hunk;
};

std::vector<Slot> slots_of(std::span<const ChangedFile> files) {
  std::vector<Slot> slots;
  std::uint32_t hunk{};
  for (const std::uint32_t at : plan_detail::indexes(files.size())) {
    const std::string& path = files[at].diff.new_path;
    if (files[at].diff.hunks.empty()) {
      slots.push_back(Slot{.id = path + ":0", .file = at, .hunk = std::nullopt});
    }
    for (const Hunk& each : files[at].diff.hunks) {
      slots.push_back(
          Slot{.id = path + ":" + std::to_string(each.old_start), .file = at, .hunk = hunk});
      ++hunk;
    }
  }
  return slots;
}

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
  std::vector<std::vector<std::string>> ids(files.size());
  for (const Slot& slot : slots_of(files)) {
    ids[slot.file].push_back(slot.id);
  }
  nlohmann::ordered_json commits = nlohmann::ordered_json::array();
  for (const Commit& commit : saved.plan.commits) {
    nlohmann::ordered_json hunks = nlohmann::ordered_json::array();
    for (const std::uint32_t at : commit.files) {
      for (const std::string& id : ids[at]) {
        hunks.push_back(id);
      }
    }
    nlohmann::ordered_json entry = {{"hunks", hunks}};
    if (commit.mechanical) {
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
  std::map<std::string, Slot> left;
  for (const Slot& slot : slots) {
    left.emplace(slot.id, slot);
  }
  const auto hunk_count =
      std::ranges::count_if(slots, [](const Slot& slot) { return slot.hunk.has_value(); });
  SavedPlan saved{
      .base = base.get<std::string>(),
      .tree = tree.get<std::string>(),
      .plan =
          Plan{.commits = {},
               .hunk_commit = std::vector<std::uint32_t>(static_cast<std::size_t>(hunk_count))}};
  std::vector<std::optional<std::uint32_t>> owner(files.size());
  for (const nlohmann::json& commit : commits) {
    const nlohmann::json& hunks = field(commit, "hunks");
    const nlohmann::json& kind = field(commit, "kind");
    if (!hunks.is_array() || hunks.empty() || !(kind.is_null() || kind == "mechanical")) {
      return std::nullopt;
    }
    const auto number = static_cast<std::uint32_t>(saved.plan.commits.size());
    Commit& planned =
        saved.plan.commits.emplace_back(Commit{.files = {}, .mechanical = !kind.is_null()});
    for (const nlohmann::json& id : hunks) {
      const auto slot = id.is_string() ? left.find(id.get<std::string>()) : left.end();
      if (slot == left.end() || owner[slot->second.file].value_or(number) != number) {
        return std::nullopt;
      }
      const Slot& found = slot->second;
      if (!owner[found.file]) {
        planned.files.push_back(found.file);
      }
      owner[found.file] = number;
      if (found.hunk) {
        saved.plan.hunk_commit[*found.hunk] = number;
      }
      left.erase(slot);
    }
  }
  if (!left.empty()) {
    return std::nullopt;
  }
  return saved;
}
}
