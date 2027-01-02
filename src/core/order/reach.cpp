#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <ranges>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;

namespace {
std::vector<std::vector<std::uint32_t>> classes_of(const Graph& next) {
  std::map<std::vector<std::uint32_t>, std::uint32_t> class_of;
  std::vector<std::vector<std::uint32_t>> members;
  for (const std::uint32_t at : indexes(next.size())) {
    const auto size = static_cast<std::uint32_t>(members.size());
    const std::uint32_t found = class_of.try_emplace(next[at], size).first->second;
    members.resize(class_of.size());
    members[found].push_back(at);
  }
  return members;
}
}

std::vector<std::int64_t> reach_counts(const Graph& next) {
  const std::vector<std::vector<std::uint32_t>> members = classes_of(next);
  const auto size = static_cast<std::uint32_t>(next.size());
  const auto classes = static_cast<std::uint32_t>(members.size());
  const Visits order = finish_order(next, plan_detail::index_list(next.size()));
  std::vector<std::int64_t> count(size);
  constexpr std::uint32_t width = std::numeric_limits<std::uint64_t>::digits;
  constexpr std::uint32_t chunk = std::numeric_limits<std::uint8_t>::digits;
  for (const std::uint32_t block : indexes(classes / width + 1)) {
    const std::uint32_t first = block * width;
    std::vector<std::uint64_t> own(size);
    std::vector<std::vector<std::int64_t>> sums(width / chunk, std::vector<std::int64_t>{0});
    for (const std::uint32_t at : std::views::iota(first, std::min(first + width, classes))) {
      for (const std::uint32_t member : members[at]) {
        own[member] = std::uint64_t{1} << (at % width);
      }
      std::vector<std::int64_t>& sum = sums[at % width / chunk];
      const auto weight = static_cast<std::int64_t>(members[at].size());
      for (const std::uint32_t value : indexes(sum.size())) {
        sum.push_back(sum[value] + weight);
      }
    }
    std::vector<std::uint64_t> reached(size);
    for (const std::uint32_t at : order | std::views::values | std::views::reverse) {
      for (const std::uint32_t part : indexes(sums.size())) {
        count[at] += sums[part][static_cast<std::uint8_t>(reached[at] >> (part * chunk))];
      }
      reached[at] |= own[at];
      for (const std::uint32_t to : next[at]) {
        reached[to] |= reached[at];
      }
    }
  }
  return count;
}
}
