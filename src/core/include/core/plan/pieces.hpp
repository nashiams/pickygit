#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
struct Slot {
  std::uint32_t file{};
  std::optional<std::uint32_t> hunk{};
  std::string signs{};
};
using Pieces = std::map<Spot, std::vector<Piece>>;
std::vector<Slot> slots_of(std::span<const ChangedFile> files);
std::string id_of(std::span<const ChangedFile> files, std::span<const Slot> slots,
                  const Piece& piece);
std::optional<Piece> piece_named(std::span<const Slot> slots,
                                 const std::map<std::string, std::uint32_t>& slot_of,
                                 std::string_view id);
Pieces pieces_of(const Plan& planned);
std::vector<std::uint32_t> files_in(std::span<const Slot> slots, std::span<const Piece> pieces);
struct CommitNumbers {
  std::vector<std::uint32_t> first{};
  std::vector<std::uint32_t> last{};
  std::set<std::uint32_t> migrates{};
};
CommitNumbers commit_numbers(std::span<const ChangedFile> files, std::span<const Slot> slots,
                             const Plan& planned, const Pieces& pieces);
struct Holding {
  std::uint32_t file{};
  std::uint32_t added{};
  std::uint32_t removed{};
  bool creates{};
  bool ends{};
};
std::vector<std::vector<Holding>> holdings(std::span<const ChangedFile> files,
                                           std::span<const Slot> slots, const Plan& planned);
}
