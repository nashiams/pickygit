#pragma once
#include <compare>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>
namespace pickygit {
struct Candidate {
  bool suffix{};
  std::string text{};
  auto operator<=>(const Candidate&) const = default;
};
using Import = std::vector<Candidate>;
using PathIndex = std::multimap<Candidate, std::uint32_t>;
PathIndex index_paths(std::span<const std::string> paths);
std::vector<std::uint32_t> imported(const PathIndex& index, std::uint32_t importer,
                                    std::span<const Import> imports);
}
