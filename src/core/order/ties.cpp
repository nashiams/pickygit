#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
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
  for (const ChangedFile& file : files) {
    ties.folder.push_back(file.diff.new_path);
  }
  for (const std::uint32_t at : indexes(files.size())) {
    const std::uint32_t node = group[at];
    ties.folder[node] = std::min(ties.folder[node], files[at].diff.new_path);
    if (!plan_detail::added(files[at].diff)) {
      ties.fresh[node] = false;
    }
    for (const std::uint32_t other : indexes(files.size())) {
      if (other != at && group[other] == other && seen[other][at]) {
        ++ties.dependents[at];
      }
    }
  }
  for (std::string& folder : ties.folder) {
    folder = plan_detail::folder_of(folder);
  }
  return ties;
}

Tie tie_of(const Ties& ties, std::uint32_t node, const std::optional<std::string>& previous) {
  return Tie{.elsewhere = previous != ties.folder[node],
             .fewer_dependents = -ties.dependents[node],
             .edit = !ties.fresh[node]};
}
}
