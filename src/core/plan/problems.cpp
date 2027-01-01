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
struct Rings {
  std::vector<std::uint32_t> of{};
  std::vector<std::size_t> files{};
};

Rings rings_of(Graph next, const CommitNumbers& numbers, std::size_t commits) {
  const std::size_t files = next.size();
  next.resize(files + commits + 1);
  for (const std::uint32_t file : indexes(files)) {
    const std::vector<std::uint32_t> needed = std::exchange(next[file], {});
    if (numbers.last[file] > 0) {
      std::ranges::copy(needed, std::back_inserter(next[files + numbers.last[file]]));
      next[file].push_back(static_cast<std::uint32_t>(files) + numbers.first[file]);
    }
  }
  const std::vector<std::uint32_t> ring =
      order_detail::loops_of(next, plan_detail::index_list(next.size()));
  Rings rings{.files = std::vector<std::size_t>(next.size())};
  rings.of.assign(ring.begin() + static_cast<std::ptrdiff_t>(files), ring.end());
  for (const std::uint32_t last : numbers.last) {
    ++rings.files[rings.of[last]];
  }
  return rings;
}

std::vector<std::uint32_t> mates(const Rings& rings) {
  std::vector<std::uint32_t> above(rings.files.size());
  std::vector<std::uint32_t> mate(rings.of.size());
  for (const std::uint32_t number : indexes(mate.size()) | std::views::reverse) {
    mate[number] = std::exchange(above[rings.of[number]], number);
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
  const plan_detail::Graph waits = order_detail::all_of(links.waits);
  const Rings rings = rings_of(waits, numbers, planned.commits.size());
  const std::vector<std::uint32_t> mate = mates(rings);
  for (const std::uint32_t at : indexes(planned.commits.size())) {
    const std::uint32_t number = at + 1;
    const bool big = rings.files[rings.of[number]] > order_detail::largest_loop;
    std::uint32_t needs{};
    std::uint32_t loses{};
    std::uint32_t misses{};
    for (const std::uint32_t file :
         files_in(slots, pieces[Spot{.held = Held::commit, .commit = at}])) {
      for (const std::uint32_t to : waits[file]) {
        if (numbers.last[file] == number) {
          const std::uint32_t first = numbers.first[to];
          const bool lost = big && rings.of[first] == rings.of[number];
          (lost ? loses : needs) = std::max(lost ? loses : needs, first);
          misses = std::max(misses, gone[to]);
        }
      }
    }
    if (needs > number && !numbers.migrates.contains(number)) {
      found.order.push_back(OutOfOrder{.n = number, .needs = needs, .mate = mate[number]});
    }
    if (loses > number && !numbers.migrates.contains(number)) {
      found.warnings.push_back(OutOfOrder{.n = number, .needs = loses, .mate = mate[number]});
    }
    if (misses > 0) {
      found.left_out.push_back(NeedsLeftOut{.n = number, .hunk = found.left_out_ids[misses - 1]});
    }
  }
  return found;
}

bool sound(const Problems& found) {
  return found.order.empty() && found.unplaced.empty() && found.left_out.empty();
}
}
