#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"

namespace pickygit {
using plan_detail::Graph;
using plan_detail::indexes;

namespace {
std::vector<std::uint32_t> highest(const Graph& waits, std::span<const std::uint32_t> of_files) {
  std::vector<std::uint32_t> found(waits.size());
  for (const std::uint32_t file : indexes(waits.size())) {
    for (const std::uint32_t to : waits[file]) {
      found[file] = std::max(found[file], of_files[to]);
    }
  }
  return found;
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
  const std::vector<std::uint32_t> ring =
      order_detail::loops_of(next, plan_detail::index_list(next.size()));
  std::vector<std::uint32_t> above(ring.size());
  std::vector<std::uint32_t> mate(commits);
  for (const std::uint32_t at : indexes(commits) | std::views::reverse) {
    mate[at] = std::exchange(above[ring[before + at + 1]], at + 1);
  }
  return mate;
}
}

Problems problems(std::span<const ChangedFile> files, std::span<const Slot> slots,
                  const Plan& planned, const Links& links) {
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
    if (numbers.last[file] == 0) {
      gone[file] = static_cast<std::uint32_t>(found.left_out_ids.size());
    }
  }
  const std::vector<std::uint32_t> needed = highest(links.waits, numbers.first);
  const std::vector<std::uint32_t> missed = highest(links.waits, gone);
  const std::vector<std::uint32_t> mate = mates(links.waits, numbers, planned.commits.size());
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
