#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
inline std::vector<Piece> named(std::span<const ChangedFile> files,
                                const std::vector<std::string>& ids) {
  const std::vector<Slot> slots = slots_of(files);
  std::map<std::string, std::uint32_t> slot_of;
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    slot_of.emplace(id_of(files, slots, Piece{.slot = slot}), slot);
  }
  std::vector<Piece> pieces;
  for (const std::string& id : ids) {
    const std::optional<Piece> piece = piece_named(slots, slot_of, id);
    pieces.push_back(piece.value_or(Piece{.slot = static_cast<std::uint32_t>(slots.size())}));
  }
  return pieces;
}

inline std::vector<std::string> laid_out(std::span<const ChangedFile> files, const Plan& planned) {
  const std::vector<Slot> slots = slots_of(files);
  std::vector<std::string> lines;
  for (const auto& [spot, pieces] : pieces_of(planned)) {
    std::string line = spot.held == Held::commit     ? "#" + std::to_string(spot.commit + 1)
                       : spot.held == Held::unplaced ? "unplaced"
                                                     : "left out";
    for (const Piece& piece : pieces) {
      line += " " + id_of(files, slots, piece);
    }
    lines.push_back(line);
  }
  return lines;
}

inline Spot in(std::uint32_t commit) { return Spot{.held = Held::commit, .commit = commit}; }

constexpr Spot unplaced{.held = Held::unplaced};
constexpr Spot left_out{.held = Held::left_out};
}
