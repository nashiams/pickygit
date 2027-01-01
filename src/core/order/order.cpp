#include <algorithm>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/imports/imports.hpp"
#include "core/order/order.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::order_detail {
using plan_detail::Groups;
using plan_detail::indexes;
using plan_detail::Place;

namespace {
struct Key {
  Place place;
  std::optional<Tie> tie;
  std::uint32_t position;
  auto operator<=>(const Key&) const = default;
};

struct Ready {
  std::set<Key> all{};
  std::map<std::pair<std::string, Place>, std::set<Key>> in_folder{};
};

struct Queue {
  const Ties& ties;
  std::span<const Place> own;
  std::vector<Place> place;
  std::vector<std::uint32_t> position;
  std::ptrdiff_t unplaced;
  Ready ready;
  std::size_t files;
  std::vector<std::uint32_t> waits;
  Graph needed_by;
};

void add(Ready& ready, const Key& key, const std::string& folder) {
  ready.all.insert(key);
  ready.in_folder[{folder, key.place}].insert(key);
}

void remove(Ready& ready, const Key& key, const std::string& folder) {
  ready.all.erase(key);
  std::set<Key>& near = ready.in_folder[{folder, key.place}];
  near.erase(key);
  if (near.empty()) {
    ready.in_folder.erase({folder, key.place});
  }
}

Key first_of(const std::set<Key>& keys) { return std::views::all(keys).front(); }

Key best_of(const Ready& ready, const std::string& previous) {
  const Key first = first_of(ready.all);
  if (first.tie && ready.in_folder.contains({previous, first.place})) {
    return first_of(ready.in_folder.at({previous, first.place}));
  }
  return first;
}

void enter(Queue& queue, std::uint32_t node) {
  const bool held = queue.own[node] == Place::last && queue.unplaced > 0;
  add(queue.ready,
      Key{.place = queue.place[node],
          .tie = held ? std::optional<Tie>{} : tie_of(queue.ties, node),
          .position = queue.position[node]},
      queue.ties.folder[node]);
}

void release(Queue& queue, std::span<const std::uint32_t> left) {
  std::vector<Key> held;
  std::ranges::copy_if(queue.ready.all, std::back_inserter(held),
                       [](const Key& key) { return !key.tie; });
  for (Key key : held) {
    const std::string& folder = queue.ties.folder[left[key.position]];
    remove(queue.ready, key, folder);
    key.tie = tie_of(queue.ties, left[key.position]);
    add(queue.ready, key, folder);
  }
}

void settle(Queue& queue, std::span<std::uint32_t> rank, std::uint32_t node) {
  std::vector<std::uint32_t> passed{node};
  for (const std::uint32_t step : indexes(rank.size())) {
    if (step == passed.size()) {
      break;
    }
    rank[passed[step]] = rank[node];
    for (const std::uint32_t after : queue.needed_by[passed[step]]) {
      --queue.waits[after];
      queue.place[after] = std::max(queue.place[after], queue.place[node]);
      if (queue.waits[after] == 0 && after < queue.files) {
        enter(queue, after);
      } else if (queue.waits[after] == 0) {
        passed.push_back(after);
      }
    }
  }
}

std::vector<bool> migrations_of(std::span<const ChangedFile> files,
                                std::span<const std::uint32_t> group) {
  std::vector<bool> migrates(group.size());
  for (const std::uint32_t at : indexes(files.size())) {
    if (plan_detail::place_of(files[at]) == Place::last && !plan_detail::deleted(files[at].diff)) {
      migrates[group[at]] = true;
    }
  }
  return migrates;
}

std::vector<std::set<std::uint32_t>> needs_of(std::span<const ChangedFile> files,
                                              const Groups& groups, std::span<const Place> own,
                                              const std::vector<bool>& migrates) {
  std::vector<std::uint32_t> waiting;
  for (const std::uint32_t at : indexes(files.size())) {
    const std::uint32_t group = groups.of[at];
    if (!migrates[group] && (own[group] != Place::first || plan_detail::deleted(files[at].diff))) {
      waiting.push_back(at);
    }
  }
  std::vector<std::set<std::uint32_t>> needs(groups.of.size());
  std::vector<bool> passed(groups.of.size());
  for (const std::uint32_t step : indexes(groups.of.size())) {
    if (step == waiting.size()) {
      break;
    }
    const std::uint32_t loop = groups.loop[waiting[step]];
    for (const std::uint32_t to : groups.next[waiting[step]]) {
      if (groups.loop[to] != loop) {
        needs[loop].insert(groups.of[to]);
      } else if (to >= files.size() && !passed[to]) {
        passed[to] = true;
        waiting.push_back(to);
      }
    }
  }
  for (const std::uint32_t hub : indexes(files.size(), groups.of.size())) {
    for (const std::uint32_t to : groups.next[hub]) {
      needs[hub].insert(groups.of[to]);
    }
    needs[hub].erase(hub);
  }
  return needs;
}

using Span = std::tuple<std::uint32_t, std::size_t, std::size_t, std::size_t>;
using Sets = std::map<std::vector<std::uint32_t>, std::uint32_t>;

struct Side {
  std::vector<std::string> paths{};
  std::vector<bool> in_packages{};
  std::vector<std::span<const Import>> imports{};
};

bool packaged(const std::optional<Language>& language) {
  return language.transform([](const Language& known) { return known.modules; }) == Modules::folder;
}

Side side_of(std::span<const ChangedFile> files, bool old) {
  Side side;
  for (const ChangedFile& file : files) {
    const bool gone = old ? plan_detail::added(file.diff) : plan_detail::deleted(file.diff);
    side.paths.push_back(gone ? std::string{} : old ? file.diff.old_path : file.diff.new_path);
    side.in_packages.push_back(packaged(old ? file.old_language : file.language));
    side.imports.emplace_back(old ? file.old_imports : file.imports);
  }
  return side;
}

std::vector<std::uint32_t> members_of(std::span<const PathKey> range) {
  std::set<std::uint32_t> members;
  for (const PathKey& key : range) {
    members.insert(key.path);
  }
  return {members.begin(), members.end()};
}

std::uint32_t set_node(std::vector<std::uint32_t> members, Sets& sets, Graph& next) {
  const auto [set, added] = sets.try_emplace(members, static_cast<std::uint32_t>(next.size()));
  if (added) {
    next.push_back(std::move(members));
  }
  return set->second;
}

void add(const Graph& more, std::size_t files, std::uint32_t by, Graph& all) {
  all.resize(std::max(all.size(), more.size() + by));
  for (const std::uint32_t from : indexes(more.size())) {
    for (const std::uint32_t to : more[from]) {
      all[from < files ? from : from + by].push_back(to < files ? to : to + by);
    }
  }
}

Graph resolved(const Side& side, Sets& sets, Graph& next) {
  const PathIndex index = index_paths(side.paths, side.in_packages);
  std::map<Span, std::uint32_t> spans;
  Graph uses(side.paths.size());
  for (const std::uint32_t at : indexes(side.paths.size())) {
    for (const Import& import : side.imports[at]) {
      for (const std::span<const PathKey> range : ranges_of(index, import)) {
        const PathKey& first = range.front();
        if (first.path == range.back().path) {
          uses[at].push_back(first.path);
        } else {
          const auto [span, fresh] =
              spans.try_emplace(Span{first.path, first.from, first.size, range.size()});
          if (fresh) {
            span->second = set_node(members_of(range), sets, next);
          }
          uses[at].push_back(span->second);
        }
      }
    }
  }
  return uses;
}

Links import_edges(std::span<const ChangedFile> files) {
  Links found{.firm = Graph(files.size()), .yields = Graph(files.size()), .imported = {}};
  Sets sets;
  const Graph now = resolved(side_of(files, false), sets, found.firm);
  Graph old_only(found.firm.size());
  Graph old = resolved(side_of(files, true), sets, old_only);
  found.imported = found.firm;
  for (const std::uint32_t at : indexes(files.size())) {
    std::ranges::sort(old[at]);
    for (const std::uint32_t node : now[at]) {
      (std::ranges::binary_search(old[at], node) ? found.yields : found.firm)[at].push_back(node);
      found.imported[at].push_back(node);
    }
  }
  return found;
}

Links deletion_edges(std::span<const ChangedFile> files) {
  Graph next(files.size());
  Sets sets;
  const Graph uses = resolved(side_of(files, true), sets, next);
  std::vector<bool> waits(next.size(), true);
  for (const std::uint32_t at : indexes(files.size())) {
    waits[at] = plan_detail::deleted(files[at].diff);
  }
  for (const std::uint32_t relay : indexes(files.size(), next.size())) {
    for (const std::uint32_t member : std::exchange(next[relay], {})) {
      if (waits[member]) {
        next[member].push_back(relay);
      }
    }
  }
  for (const std::uint32_t at : indexes(uses.size())) {
    for (const std::uint32_t node : uses[at]) {
      if (waits[node]) {
        next[node].push_back(at);
      }
    }
  }
  return Links{.firm = std::move(next), .yields = {}, .imported = {}};
}
}

std::array<Links, 2> rules_of(std::span<const ChangedFile> files) {
  return {import_edges(files), deletion_edges(files)};
}

Links joined(std::span<const Links> rules, std::size_t files) {
  Links all{.firm = Graph(files), .yields = {}, .imported = {}};
  for (const Links& rule : rules) {
    const auto by = static_cast<std::uint32_t>(all.firm.size() - files);
    add(rule.firm, files, by, all.firm);
    add(rule.yields, files, by, all.yields);
    add(rule.imported, files, by, all.imported);
    all.firm.resize(std::max({all.firm.size(), all.yields.size(), all.imported.size()}));
  }
  return all;
}

std::vector<std::uint32_t> ranks(std::span<const ChangedFile> files, const Groups& groups,
                                 std::span<const std::uint32_t> left, std::span<const Place> own,
                                 const Ties& ties) {
  const std::span<const std::uint32_t> group = groups.of;
  const std::vector<bool> migrates = migrations_of(files, group);
  const std::vector<std::set<std::uint32_t>> needs = needs_of(files, groups, own, migrates);
  Queue queue{.ties = ties,
              .own = own,
              .place = std::vector<Place>(own.begin(), own.end()),
              .position = std::vector<std::uint32_t>(group.size()),
              .unplaced = std::ranges::count(migrates, true),
              .ready = {},
              .files = files.size(),
              .waits = std::vector<std::uint32_t>(group.size()),
              .needed_by = Graph(group.size())};
  for (const std::uint32_t node : indexes(group.size())) {
    queue.waits[node] = static_cast<std::uint32_t>(needs[node].size());
    for (const std::uint32_t need : needs[node]) {
      queue.needed_by[need].push_back(node);
    }
  }
  for (const std::uint32_t at : indexes(left.size())) {
    queue.position[left[at]] = at;
    if (queue.waits[left[at]] == 0) {
      enter(queue, left[at]);
    }
  }
  std::vector<std::uint32_t> rank(group.size());
  for (const std::uint32_t hub : indexes(files.size(), group.size())) {
    if (needs[hub].empty()) {
      settle(queue, rank, hub);
    }
  }
  std::optional<std::string> previous;
  for (const std::uint32_t step : indexes(left.size())) {
    const Key best = previous ? best_of(queue.ready, *previous) : first_of(queue.ready.all);
    const std::uint32_t node = left[best.position];
    remove(queue.ready, best, ties.folder[node]);
    rank[node] = step;
    previous = ties.folder[node];
    if (migrates[node]) {
      --queue.unplaced;
      if (queue.unplaced == 0) {
        release(queue, left);
      }
    }
    settle(queue, rank, node);
  }
  for (const std::uint32_t node : indexes(group.size())) {
    PICKYGIT_ASSERT(std::ranges::all_of(
        needs[node], [&](std::uint32_t need) { return rank[need] <= rank[node]; }));
  }
  for (const std::uint32_t hub : indexes(files.size(), group.size())) {
    PICKYGIT_ASSERT(needs[hub].empty() || std::ranges::any_of(needs[hub], [&](std::uint32_t need) {
                      return rank[need] == rank[hub];
                    }));
  }
  for (const std::uint32_t at : indexes(files.size())) {
    rank[at] = rank[group[at]];
  }
  return rank;
}
}

namespace pickygit {
Links links_of(std::span<const ChangedFile> files) {
  return order_detail::joined(order_detail::rules_of(files), files.size());
}
}
