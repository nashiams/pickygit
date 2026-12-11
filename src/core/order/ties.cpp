#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::indexes;

Ties ties_of(std::span<const ChangedFile> files, std::span<const std::uint32_t> group,
             const std::vector<std::vector<bool>>& seen) {
  Ties ties{.folder = {},
            .dependents = std::vector<std::int64_t>(files.size()),
            .fresh = std::vector<bool>(files.size(), true)};
  std::vector<std::pair<bool, std::string>> first;
  for (const ChangedFile& file : files) {
    first.emplace_back(plan_detail::is_test(file), file.diff.new_path);
  }
  for (const std::uint32_t at : indexes(files.size())) {
    const std::uint32_t node = group[at];
    first[node] = std::min(first[node], first[at]);
    if (!plan_detail::added(files[at].diff)) {
      ties.fresh[node] = false;
    }
    for (const std::uint32_t other : indexes(files.size())) {
      if (other != at && group[other] == other && seen[other][at]) {
        ++ties.dependents[at];
      }
    }
  }
  for (const std::pair<bool, std::string>& file : first) {
    ties.folder.push_back(plan_detail::folder_of(file.second));
  }
  return ties;
}

Tie tie_of(const Ties& ties, std::uint32_t node, const std::optional<std::string>& previous) {
  return Tie{.elsewhere = previous != ties.folder[node],
             .fewer_dependents = -ties.dependents[node],
             .edit = !ties.fresh[node]};
}
}
