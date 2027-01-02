#include <bit>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>

#include "core/group/group.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
constexpr std::uint64_t one = std::uint64_t{1} << 16;
constexpr std::uint64_t root_bits = 32;
constexpr std::uint64_t folder_percent = 10;
constexpr std::uint64_t edits_percent = 50;
constexpr std::uint64_t log2_of_e_inverse = 45426;

std::uint64_t holding_of(const Documents& documents, std::string_view word) {
  const auto found = documents.holding.find(word);
  return found == documents.holding.end() ? 0 : found->second;
}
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

Weights weights_of(std::string_view path, const Said& said, const Documents& documents) {
  Weights weights;
  std::uint64_t squares = 0;
  for (const std::string& word : said.words) {
    const std::uint64_t weight = idf(documents.count, holding_of(documents, word));
    weights.emplace_hint(weights.end(), word, weight);
    squares += weight * weight;
  }
  const std::uint64_t norm = isqrt(squares);
  for (auto& entry : weights) {
    entry.second = (entry.second << 16) / norm;
  }
  weights["/" + plan_detail::folder_of(path)] = isqrt(folder_percent * one * one / 100);
  for (const std::string& edit : said.edits) {
    weights[edit] = isqrt(edits_percent * one * one / 100 / said.edits.size());
  }
  return weights;
}
}
