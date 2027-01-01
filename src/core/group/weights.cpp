#include <bit>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/group/group.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
constexpr std::uint64_t one = std::uint64_t{1} << 16;
constexpr std::uint64_t root_bits = 32;
constexpr std::uint64_t folder_percent = 10;
constexpr std::uint64_t log2_of_e_inverse = 45426;
}

std::uint64_t holding_of(const Documents& documents, std::string_view word) {
  const auto found = documents.holding.find(word);
  return found == documents.holding.end() ? 0 : found->second;
}

bool common(const Documents& documents, std::string_view word, std::uint64_t limit) {
  return limit >= 2 && holding_of(documents, word) > limit;
}

std::uint64_t isqrt(std::uint64_t value) {
  std::uint64_t root = 0;
  for (const std::uint64_t bit :
       std::views::iota(std::uint64_t{}, root_bits) | std::views::reverse) {
    const std::uint64_t next = root | (std::uint64_t{1} << bit);
    if (next * next <= value) {
      root = next;
    }
  }
  return root;
}

std::uint64_t idf(std::uint64_t count, std::uint64_t holding) {
  const std::uint64_t ratio = ((count + 1) << 16) / (holding + 1);
  const std::uint64_t shift = static_cast<std::uint64_t>(std::bit_width(ratio)) - 17;
  return one + ((((shift << 16) + (ratio >> shift) - one) * log2_of_e_inverse) >> 16);
}

Weights weights_of(std::string_view path, std::span<const std::string> words,
                   const Documents& documents) {
  std::vector<std::uint64_t> idfs;
  std::uint64_t squares = 0;
  for (const std::string& word : words) {
    idfs.push_back(idf(documents.count, holding_of(documents, word)));
    squares += idfs.back() * idfs.back();
  }
  const std::uint64_t norm = isqrt(squares);
  Weights weights{{"/" + plan_detail::folder_of(path), isqrt(folder_percent * one * one / 100)}};
  for (const std::size_t at : std::views::iota(std::size_t{}, words.size())) {
    weights[words[at]] = (idfs[at] << 16) / norm;
  }
  return weights;
}
}
