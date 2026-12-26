#include <algorithm>
#include <bit>
#include <cstdint>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/group/group.hpp"

namespace pickygit {
namespace {
constexpr std::uint64_t one = std::uint64_t{1} << 16;
constexpr std::uint64_t root_bits = 32;
constexpr std::uint64_t folder_percent = 10;
constexpr std::uint64_t log2_of_e_inverse = 45426;

std::uint64_t holding_of(const Documents& documents, std::string_view word) {
  std::uint64_t holding = 0;
  const auto [first, last] = documents.holding.equal_range(word);
  for (const auto& entry : std::ranges::subrange(first, last)) {
    holding = entry.second;
  }
  return holding;
}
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
  Weights weights{Weight{.key = "/" + std::string(path.substr(0, path.rfind('/') + 1)),
                         .value = isqrt(folder_percent * one * one / 100)}};
  for (const std::size_t at : std::views::iota(std::size_t{}, words.size())) {
    weights.push_back(Weight{.key = words[at], .value = (idfs[at] << 16) / norm});
  }
  return weights;
}

std::uint64_t dot_of(std::span<const Weight> one_file, std::span<const Weight> other) {
  std::uint64_t dot = 0;
  for (const Weight& weight : one_file) {
    for (const Weight& match : std::ranges::equal_range(other, weight.key, {}, &Weight::key)) {
      dot += weight.value * match.value;
    }
  }
  return dot;
}
}
