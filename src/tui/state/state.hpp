#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"
#include "tui/tui.hpp"
namespace pickygit::tui_detail {
constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
constexpr std::size_t git_context = 3;
constexpr auto filters = std::to_array<std::string_view>(
    {"every commit", "unreviewed", "flagged", "changes existing code"});
constexpr std::string_view undone = "undone · redo: Z";
constexpr std::string_view redone = "redone · undo: z";
enum class Seen : std::uint8_t { hidden, context, changed };
struct PatchRow {
  std::size_t hunk{};
  std::size_t one{none};
  std::size_t two{none};
  Mark mark{};
  Seen seen{};
  bool added{};
  bool head{};
  std::string_view extra{};
};
constexpr std::size_t nth(auto value) {
  return static_cast<std::size_t>(std::to_underlying(value));
}
std::string numbered(std::size_t commit);
char change_of(const FileDiff& diff);
std::vector<PatchRow> patch_rows(const State& state);
std::vector<PatchRow> stops(const State& state);
bool at_cursor(const State& state, const PatchRow& row);
bool shows_change(const State& state, std::uint32_t slot);
std::optional<Spot> viewed(const State& state);
Spot spot_at(const Plan& planned, const Mark& mark);
std::uint32_t slot_here(const State& state);
std::vector<std::uint32_t> scope(const State& state);
std::vector<Mark> marks_in(const State& state, std::uint32_t slot);
void land(State& state, std::size_t file, std::optional<std::size_t> hunk = {});
void settle(State& state);
void show_commit(State& state, std::size_t commit);
std::size_t tree_row(const State& state, std::size_t file);
std::size_t position_of(const State& state, std::size_t commit);
bool refilter(State& state);
std::optional<std::size_t> next_unreviewed(const State& state, std::size_t from);
std::size_t followed(std::span<const Slot> slots, const Plan& was, const Plan& now,
                     std::size_t commit);
}
