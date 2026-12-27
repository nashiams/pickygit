#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <utility>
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
  std::vector<std::uint32_t> group = plan_detail::index_list(nodes);
  std::map<std::uint32_t, std::uint32_t> first_file;
  for (const std::uint32_t file : indexes(last.size())) {
    group[file] = last[file] == 0 ? file : first_file.try_emplace(last[file], file).first->second;
  }
  return group;
}

std::vector<std::uint32_t> mates(Graph next, const CommitNumbers& numbers, std::size_t commits) {
  const auto before = static_cast<std::uint32_t>(next.size() - 1);
  next.resize(next.size() + commits);
  for (const std::uint32_t file : indexes(numbers.last.size())) {
    const std::vector<std::uint32_t> needed = std::exchange(next[file], {});
    if (numbers.last[file] > 0) {
      std::ranges::copy(needed, std::back_inserter(next[before + numbers.last[file]]));
      next[file].push_back(before + numbers.first[file]);
    }
  }
  std::vector<std::uint32_t> ring = plan_detail::index_list(next.size());
  order_detail::merge_cycles(next, ring);
  std::vector<std::uint32_t> above(ring.size());
  std::vector<std::uint32_t> mate(commits);
  for (const std::uint32_t at : indexes(commits) | std::views::reverse) {
    mate[at] = std::exchange(above[ring[before + at + 1]], at + 1);
  }
  return mate;
}

bool brings_path(const FileDiff& diff) {
  return plan_detail::added(diff) || diff.old_path != diff.new_path;
}
}

Problems problems(std::span<const ChangedFile> files, const Plan& planned) {
  const std::vector<Slot> slots = slots_of(files);
  Pieces pieces = pieces_of(planned);
  const CommitNumbers numbers = commit_numbers(files, slots, planned, pieces);
  Problems found;
  for (const Piece& piece : pieces[Spot{.held = Held::unplaced}]) {
    found.unplaced.push_back(id_of(files, slots, piece));
  }
  std::vector<std::uint32_t> gone(files.size());
  for (const Piece& piece : pieces[Spot{.held = Held::left_out}]) {
    const std::uint32_t file = slots[piece.slot].file;
    found.left_out_ids.push_back(id_of(files, slots, piece));
    if (numbers.last[file] == 0 && brings_path(files[file].diff)) {
      gone[file] = static_cast<std::uint32_t>(found.left_out_ids.size());
    }
  }
  const order_detail::Imports imports = order_detail::import_edges(files);
  const Graph imported = order_detail::all_edges(imports);
  Graph next = imported;
  order_detail::add_deletion_edges(files, next);
  order_detail::drop_cycle_closers(imports, next, commit_groups(numbers.last, next.size()));
  const std::vector<std::uint32_t> needed = highest(next, numbers.first);
  const std::vector<std::uint32_t> missed = highest(imported, gone);
  const std::vector<std::uint32_t> mate = mates(std::move(next), numbers, planned.commits.size());
  for (const std::uint32_t at : indexes(planned.commits.size())) {
    const std::uint32_t number = at + 1;
    std::uint32_t needs{};
    std::uint32_t misses{};
    for (const std::uint32_t file :
         files_in(slots, pieces[Spot{.held = Held::commit, .commit = at}])) {
      if (numbers.last[file] == number) {
        needs = std::max(needs, needed[file]);
        misses = std::max(misses, missed[file]);
      }
    }
    if (needs > number && !numbers.migrates.contains(number)) {
      found.order.push_back(OutOfOrder{.n = number, .needs = needs, .mate = mate[at]});
    }
    if (misses > 0) {
      found.left_out.push_back(NeedsLeftOut{.n = number, .hunk = found.left_out_ids[misses - 1]});
    }
  }
  return found;
}
}
