#include <algorithm>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
using plan_detail::Graph;
using plan_detail::indexes;

namespace {
constexpr std::uint64_t kibi = 1024;
constexpr std::uint64_t mebi = kibi * kibi;

struct Tally {
  std::uint64_t deletes{};
  std::uint64_t removed{};
  std::uint64_t added{};
  std::uint64_t renames{};
  std::uint64_t modes{};
  std::uint64_t empty{};
  std::uint64_t binaries{};
  std::uint64_t bytes{};
  bool new_migration{};
  bool migration{};
};

std::string size_of(std::uint64_t bytes) {
  const auto tenths = [bytes](std::uint64_t unit) { return (bytes * 10 + unit / 2) / unit; };
  const bool small = tenths(kibi) < kibi * 10;
  const std::uint64_t shown = tenths(small ? kibi : mebi);
  return std::to_string(shown / 10) + "." + std::to_string(shown % 10) + (small ? " KB" : " MB");
}

Tally tally_of(std::span<const ChangedFile> files, std::span<const Holding> held) {
  Tally tally;
  for (const Holding& holding : held) {
    const ChangedFile& file = files[holding.file];
    const FileDiff& diff = file.diff;
    const bool gone = plan_detail::deleted(diff);
    const bool fresh = plan_detail::added(diff);
    const bool deletes = gone && holding.ends;
    const bool migration = plan_detail::place_of(file) == plan_detail::Place::last;
    tally.deletes += deletes ? 1U : 0U;
    tally.removed += deletes ? 0U : holding.removed;
    tally.added += holding.added;
    tally.renames += diff.old_path != diff.new_path ? 1U : 0U;
    tally.modes += fresh || gone || diff.old_mode == diff.new_mode ? 0U : 1U;
    tally.empty += fresh && !file.binary ? 1U : 0U;
    if (file.binary) {
      ++tally.binaries;
      tally.bytes += file.new_bytes;
    }
    tally.new_migration = tally.new_migration || (migration && fresh && holding.creates);
    tally.migration = tally.migration || migration;
  }
  return tally;
}

std::string changed(const Tally& tally) {
  if (tally.removed > 0) {
    return "changes " + many(tally.removed, "existing line");
  }
  if (tally.added > 0) {
    return "only adds lines";
  }
  if (tally.renames > 0) {
    return "renames " + many(tally.renames, "file");
  }
  if (tally.modes > 0) {
    return "changes the mode of " + many(tally.modes, "file");
  }
  return tally.empty > 0 ? "adds " + many(tally.empty, "empty file") : "";
}

Facts stated(const Tally& tally, std::uint64_t later, std::span<const std::uint32_t> imports) {
  const std::string removal = tally.deletes > 0 ? "deletes " + many(tally.deletes, "file") : "";
  const std::string size = tally.binaries > 0 ? size_of(tally.bytes) : "";
  const std::string binaries =
      size.empty() ? size : many(tally.binaries, "binary file") + ", " + size;
  const std::string depended =
      later == 0 ? "nothing later depends on it"
                 : many(later, "later commit") + (later == 1 ? " depends on it" : " depend on it");
  std::string first;
  for (const std::string& part : {tally.new_migration ? std::string("new migration") : removal,
                                  changed(tally), binaries, depended}) {
    first += part.empty() || first.empty() ? part : " \u00B7 " + part;
  }
  std::string listed;
  for (const std::uint32_t number : imports) {
    listed += (listed.empty() ? "imports #" : ", #") + std::to_string(number + 1);
  }
  const ReadingLevel reading = tally.removed > 0 ? ReadingLevel::closely
                               : later > 0       ? ReadingLevel::read
                                                 : ReadingLevel::skim;
  return Facts{.lines = listed.empty() ? std::vector{first} : std::vector{first, listed},
               .size = size,
               .flag = (tally.removed > 0 && later > 0) || tally.bytes >= mebi || tally.migration ||
                       tally.deletes > 0,
               .reading = reading,
               .imports = {imports.begin(), imports.end()}};
}

Graph imported(std::span<const ChangedFile> files, const std::vector<std::vector<Holding>>& held,
               const Graph& next) {
  Graph holders(next.size());
  for (const std::uint32_t at : indexes(held.size())) {
    for (const Holding& holding : held[at]) {
      holders[holding.file].push_back(at);
    }
  }
  for (const std::uint32_t relay : std::views::iota(static_cast<std::uint32_t>(files.size()),
                                                    static_cast<std::uint32_t>(next.size()))) {
    for (const std::uint32_t member : next[relay]) {
      std::ranges::copy(holders[member], std::back_inserter(holders[relay]));
    }
    std::ranges::sort(holders[relay]);
  }
  Graph edges(held.size());
  for (const std::uint32_t at : indexes(held.size())) {
    std::set<std::uint32_t> targets;
    for (const Holding& holding : held[at]) {
      targets.insert(next[holding.file].begin(), next[holding.file].end());
    }
    for (const std::uint32_t target : targets) {
      const std::vector<std::uint32_t>& from = holders[target];
      edges[at].insert(edges[at].end(), from.begin(), std::ranges::lower_bound(from, at));
    }
    std::ranges::sort(edges[at]);
    edges[at].erase(std::ranges::unique(edges[at]).begin(), edges[at].end());
  }
  return edges;
}

std::vector<std::int64_t> dependents(const Graph& edges) {
  const auto size = static_cast<std::uint32_t>(edges.size());
  Graph forward(size);
  std::vector<std::uint32_t> counted;
  for (const std::uint32_t at : indexes(size)) {
    for (const std::uint32_t to : edges[at]) {
      forward[size - 1 - at].push_back(size - 1 - to);
    }
    if (!edges[at].empty()) {
      counted.push_back(size - 1 - at);
    }
  }
  std::vector<std::int64_t> reached = order_detail::reach_counts(forward, counted);
  std::ranges::reverse(reached);
  return reached;
}
}

std::string many(std::uint64_t count, std::string_view noun) {
  return std::to_string(count) + " " + std::string(noun) + (count == 1 ? "" : "s");
}

std::vector<Facts> facts(std::span<const ChangedFile> files, const Plan& planned,
                         const Links& links) {
  const std::vector<std::vector<Holding>> held = holdings(files, planned);
  const Graph edges = imported(files, held, links.imported);
  const std::vector<std::int64_t> later = dependents(edges);
  std::vector<Facts> found;
  for (const std::uint32_t at : indexes(held.size())) {
    found.push_back(
        stated(tally_of(files, held[at]), static_cast<std::uint64_t>(later[at]), edges[at]));
  }
  return found;
}
}
