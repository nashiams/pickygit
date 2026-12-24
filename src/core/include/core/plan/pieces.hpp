#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
struct Slot {
  std::uint32_t file{};
  std::optional<std::uint32_t> hunk{};
  std::uint32_t lines{};
};
using Pieces = std::map<Spot, std::vector<Piece>>;
std::vector<Slot> slots_of(std::span<const ChangedFile> files);
std::string id_of(std::span<const ChangedFile> files, std::span<const Slot> slots,
                  const Piece& piece);
Pieces pieces_of(const Plan& planned);
std::vector<std::uint32_t> files_in(std::span<const Slot> slots, std::span<const Piece> pieces);
}
