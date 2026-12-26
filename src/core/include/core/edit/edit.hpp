#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct Move {
  std::vector<Piece> pieces{};
  Spot to{};
};
struct MoveToNew {
  std::vector<Piece> pieces{};
  std::uint32_t below{};
};
struct Squash {
  std::uint32_t commit{};
  bool keep_lower{};
};
struct Swap {
  std::uint32_t lower{};
};
struct Reword {
  std::uint32_t commit{};
  std::string title{};
  std::string body{};
};
struct SetNote {
  std::uint32_t commit{};
  std::string note{};
};
struct AddComment {
  std::uint32_t commit{};
  Comment comment{};
};
struct MarkReviewed {
  std::uint32_t commit{};
  bool reviewed{};
};
using Edit = std::variant<Move, MoveToNew, Squash, Swap, Reword, SetNote, AddComment, MarkReviewed>;
struct Undo {};
struct Redo {};
using Step = std::variant<Edit, Undo, Redo>;
struct History {
  SavedPlan now{};
  Plan start{};
  std::vector<Edit> done{};
  std::vector<Edit> undone{};
};
std::optional<Plan> edited(std::span<const Slot> slots, const Plan& plan, const Edit& edit);
bool take_step(std::span<const Slot> slots, History& history, const Step& step);
bool record(History& history, const Step& step);
Plan replayed(std::span<const Slot> slots, Plan plan, std::span<const Edit> edits);
Plan carried(std::span<const ChangedFile> old_files, const Plan& old_plan,
             std::span<const FileDiff> moved, std::span<const ChangedFile> new_files);
}
