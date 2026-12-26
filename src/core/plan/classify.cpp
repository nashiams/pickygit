#include <algorithm>
#include <compare>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/group/group.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
namespace {
std::vector<std::optional<std::uint32_t>> assets_of(std::span<const ChangedFile> files) {
  std::map<std::string, std::uint32_t> asset_folders;
  for (const std::uint32_t at : indexes(files.size())) {
    if (files[at].binary) {
      asset_folders.try_emplace(folder_of(files[at].diff.new_path), at);
    }
  }
  std::vector<std::optional<std::uint32_t>> assets(files.size());
  for (const std::uint32_t at : indexes(files.size())) {
    const auto folder = asset_folders.find(folder_of(files[at].diff.new_path));
    if (place_of(files[at]) == Place::first && folder != asset_folders.end()) {
      assets[at] = folder->second;
    }
  }
  return assets;
}

void join_asset_folders(std::span<const ChangedFile> files, std::span<std::uint32_t> group) {
  std::uint32_t at = 0;
  for (const std::optional<std::uint32_t>& asset : assets_of(files)) {
    unite(group, at, asset.value_or(at));
    ++at;
  }
}

void join_content(std::span<const ChangedFile> files, std::span<const std::string> sample,
                  std::span<std::uint32_t> group) {
  std::uint32_t at = 0;
  for (const std::uint32_t leader : content_groups(files, sample)) {
    unite(group, at, leader);
    ++at;
  }
  flatten(group);
}

struct Key {
  bool after_migrations;
  std::string base;
  std::string path;
  std::uint32_t at;
  auto operator<=>(const Key&) const = default;
};

std::vector<Key> keys_of(std::span<const ChangedFile> files) {
  std::vector<Key> keys;
  for (const std::uint32_t at : indexes(files.size())) {
    const bool migration = place_of(files[at]) == Place::last;
    const std::string& path = files[at].diff.new_path;
    keys.push_back(Key{.after_migrations = !migration,
                       .base = migration ? path.substr(folder_of(path).size()) : std::string{},
                       .path = path,
                       .at = at});
  }
  return keys;
}

std::vector<Place> group_places(std::span<const ChangedFile> files,
                                std::span<const std::uint32_t> group) {
  std::vector<Place> place(group.size(), Place::first);
  for (const std::uint32_t at : indexes(files.size())) {
    place[group[at]] = std::max(place[group[at]], place_of(files[at]));
  }
  for (const std::uint32_t at : indexes(files.size())) {
    place[at] = place[group[at]];
  }
  return place;
}

std::vector<std::uint32_t> ordered(std::span<const Key> keys) {
  std::vector<std::uint32_t> order(keys.size());
  std::iota(order.begin(), order.end(), std::uint32_t{});
  std::ranges::sort(order, {}, [&keys](std::uint32_t at) -> const Key& { return keys[at]; });
  return order;
}
}

std::string folder_of(std::string_view path) {
  return std::string(path.substr(0, path.rfind('/') + 1));
}

Place place_of(const ChangedFile& file) {
  if (('/' + file.diff.new_path).find("/migrations/") != std::string::npos) {
    return Place::last;
  }
  if (file.binary || file.link || !file.code) {
    return Place::first;
  }
  return Place::middle;
}

std::vector<std::uint32_t> commit_numbers(std::span<const ChangedFile> files,
                                          std::span<const std::string> sample) {
  const order_detail::Imports imports = order_detail::import_edges(files);
  const Graph imported = order_detail::all_edges(imports);
  Graph next = imported;
  order_detail::add_deletion_edges(files, next);
  std::vector<std::uint32_t> group = path_groups(files, next.size());
  join_asset_folders(files, group);
  join_content(files, sample, group);
  order_detail::drop_cycle_closers(imports, next, group);
  const Joins joins = joins_of(files, group, imported, next);
  reroute(joins, next, group);
  order_detail::merge_cycles(next, group);
  split_hubs(next, group, files.size());
  std::vector<std::uint32_t> placed = ordered(keys_of(files));
  std::erase_if(placed, [&joins](std::uint32_t at) { return joins.into[at] != at; });
  std::vector<std::uint32_t> rank =
      order_detail::ranks(files, next, group, group_places(files, group), placed,
                          order_detail::ties_of(files, group, next));
  join_tests(joins, rank);
  return rank;
}
}

namespace pickygit {
std::vector<bool> mechanical(std::span<const ChangedFile> files, const Plan& planned) {
  const std::vector<std::optional<std::uint32_t>> assets = plan_detail::assets_of(files);
  const std::vector<Slot> slots = slots_of(files);
  std::vector<bool> commits(planned.commits.size(), true);
  for (const auto& [spot, pieces] : pieces_of(planned)) {
    for (const std::uint32_t file : files_in(slots, pieces)) {
      if (spot.held == Held::commit && !assets[file]) {
        commits[spot.commit] = false;
      }
    }
  }
  return commits;
}
}
