#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numeric>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"

namespace pickygit {
using plan_detail::Graph;
using plan_detail::indexes;

namespace {
struct Numbers {
  std::vector<std::uint32_t> first;
  std::vector<std::uint32_t> last;
  std::set<std::uint32_t> migrates;
};

Numbers numbers_of(std::span<const ChangedFile> files, std::span<const Slot> slots,
                   const Plan& planned, const Pieces& pieces) {
  Numbers numbers{.first = std::vector<std::uint32_t>(files.size()),
                  .last = std::vector<std::uint32_t>(files.size()),
                  .migrates = {}};
  for (const std::uint32_t at : indexes(planned.commits.size())) {
    const std::uint32_t number = at + 1;
    for (const std::uint32_t file :
         files_in(slots, pieces.at(Spot{.held = Held::commit, .commit = at}))) {
      if (numbers.last[file] == 0) {
        numbers.first[file] = number;
      }
      numbers.last[file] = number;
      if (plan_detail::place_of(files[file]) == plan_detail::Place::last &&
          !plan_detail::deleted(files[file].diff)) {
        numbers.migrates.insert(number);
      }
    }
  }
  return numbers;
}

std::vector<std::uint32_t> highest(const Graph& next, std::span<const std::uint32_t> of_files) {
  std::vector<std::uint32_t> value(next.size());
  std::ranges::copy(of_files, value.begin());
  std::vector<std::uint32_t> found(next.size());
  for (const std::uint32_t node : indexes(next.size()) | std::views::reverse) {
    for (const std::uint32_t to : next[node]) {
      found[node] = std::max(found[node], value[to]);
    }
    if (node >= of_files.size()) {
      value[node] = found[node];
    }
  }
  return found;
}

std::vector<std::uint32_t> commit_groups(std::span<const std::uint32_t> last, std::size_t nodes) {
  std::vector<std::uint32_t> group(nodes);
  std::iota(group.begin(), group.end(), std::uint32_t{});
  std::map<std::uint32_t, std::uint32_t> first_file;
  for (const std::uint32_t file : indexes(last.size())) {
    group[file] = last[file] == 0 ? file : first_file.try_emplace(last[file], file).first->second;
  }
  return group;
}

bool brings_path(const FileDiff& diff) {
  return plan_detail::added(diff) || diff.old_path != diff.new_path;
}
}

Problems problems(std::span<const ChangedFile> files, const Plan& planned) {
  const std::vector<Slot> slots = slots_of(files);
  Pieces pieces = pieces_of(planned);
  const Numbers numbers = numbers_of(files, slots, planned, pieces);
  Problems found;
  for (const Piece& piece : pieces[Spot{.held = Held::unplaced}]) {
    found.unplaced.push_back(id_of(files, slots, piece));
  }
  std::vector<std::string> ids;
  std::vector<std::uint32_t> gone(files.size());
  for (const Piece& piece : pieces[Spot{.held = Held::left_out}]) {
    const std::uint32_t file = slots[piece.slot].file;
    if (numbers.last[file] == 0 && brings_path(files[file].diff)) {
      ids.push_back(id_of(files, slots, piece));
      gone[file] = static_cast<std::uint32_t>(ids.size());
    }
  }
  const order_detail::Imports imports = order_detail::import_edges(files);
  const Graph imported = order_detail::all_edges(imports);
  Graph next = imported;
  order_detail::add_deletion_edges(files, next);
  order_detail::drop_cycle_closers(imports, next, commit_groups(numbers.last, next.size()));
  const std::vector<std::uint32_t> needed = highest(next, numbers.first);
  const std::vector<std::uint32_t> missed = highest(imported, gone);
  std::map<std::uint32_t, std::uint32_t> needs;
  std::map<std::uint32_t, std::uint32_t> misses;
  for (const std::uint32_t file : indexes(files.size())) {
    const std::uint32_t number = numbers.last[file];
    needs[number] = std::max(needs[number], needed[file]);
    misses[number] = std::max(misses[number], missed[file]);
  }
  for (const std::uint32_t at : indexes(planned.commits.size())) {
    const std::uint32_t number = at + 1;
    if (needs[number] > number && !numbers.migrates.contains(number)) {
      found.order.push_back(OutOfOrder{.n = number, .needs = needs[number]});
    }
    if (misses[number] > 0) {
      found.left_out.push_back(NeedsLeftOut{.n = number, .hunk = ids[misses[number] - 1]});
    }
  }
  return found;
}
}
