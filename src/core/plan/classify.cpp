#include <algorithm>
#include <compare>
#include <cstdint>
#include <map>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
namespace {
std::vector<bool> join_asset_folders(std::span<const ChangedFile> files,
                                     std::span<std::uint32_t> group) {
  std::map<std::string, std::uint32_t> asset_folders;
  for (const std::uint32_t at : indexes(files.size())) {
    if (files[at].binary) {
      asset_folders.try_emplace(folder_of(files[at].diff.new_path), at);
    }
  }
  std::vector<bool> mechanical;
  for (const std::uint32_t at : indexes(files.size())) {
    const auto folder = asset_folders.find(folder_of(files[at].diff.new_path));
    mechanical.push_back(place_of(files[at]) == Place::first && folder != asset_folders.end());
    if (mechanical.back()) {
      unite(group, at, folder->second);
    }
  }
  flatten(group);
  return mechanical;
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

std::vector<Commit> place_commits(std::span<const ChangedFile> files) {
  const Graph imports = order_detail::import_edges(files);
  Graph next = imports;
  order_detail::add_deletion_edges(files, next);
  std::vector<std::uint32_t> group = path_groups(files, next.size());
  const std::vector<bool> mechanical = join_asset_folders(files, group);
  const Joins joins = joins_of(files, group, imports, next);
  reroute(joins, next, group);
  order_detail::merge_cycles(next, group);
  split_hubs(next, group, files.size());
  std::vector<std::uint32_t> order = ordered(keys_of(files));
  std::vector<std::uint32_t> placed = order;
  std::erase_if(placed, [&joins](std::uint32_t at) { return joins.into[at] != at; });
  std::vector<std::uint32_t> rank =
      order_detail::ranks(files, next, group, group_places(files, group), placed,
                          order_detail::ties_of(files, group, next));
  join_tests(joins, rank);
  std::ranges::stable_sort(order, {}, [&rank](std::uint32_t at) { return rank[at]; });
  std::vector<Commit> commits = commits_in(order, rank);
  for (Commit& commit : commits) {
    commit.mechanical = std::ranges::all_of(
        commit.files, [&mechanical](std::uint32_t at) { return mechanical[at]; });
  }
  return commits;
}
}
