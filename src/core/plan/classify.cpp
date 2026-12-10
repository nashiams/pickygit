#include <algorithm>
#include <compare>
#include <cstdint>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
namespace {
enum class Place { first, middle, last };

auto indexes(std::span<const ChangedFile> files) {
  return std::views::iota(std::uint32_t{}, static_cast<std::uint32_t>(files.size()));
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

std::vector<bool> join_asset_folders(std::span<const ChangedFile> files,
                                     std::span<std::uint32_t> group) {
  std::map<std::string, std::uint32_t> asset_folders;
  for (const std::uint32_t at : indexes(files)) {
    if (files[at].binary) {
      asset_folders.try_emplace(folder_of(files[at].diff.new_path), at);
    }
  }
  std::vector<bool> mechanical;
  for (const std::uint32_t at : indexes(files)) {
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
  Place place;
  bool after_migrations;
  std::string base;
  std::string path;
  std::uint32_t at;
  auto operator<=>(const Key&) const = default;
};

std::vector<std::uint32_t> placed_order(std::span<const ChangedFile> files,
                                        std::span<const std::uint32_t> group) {
  std::vector<Place> group_place(files.size(), Place::first);
  for (const std::uint32_t at : indexes(files)) {
    Place& place = group_place[group[at]];
    place = std::max(place, place_of(files[at]));
  }
  std::vector<Key> keys;
  for (const std::uint32_t at : indexes(files)) {
    const Place place = group_place[group[at]];
    const bool migration = place_of(files[at]) == Place::last;
    const std::string& path = files[at].diff.new_path;
    keys.push_back(Key{.place = place,
                       .after_migrations = !migration,
                       .base = migration ? path.substr(folder_of(path).size()) : std::string{},
                       .path = path,
                       .at = at});
  }
  std::ranges::sort(keys);
  std::vector<std::uint32_t> order;
  for (const Key& key : keys) {
    order.push_back(key.at);
  }
  return order;
}
}

std::vector<Commit> place_commits(std::span<const ChangedFile> files) {
  std::vector<std::uint32_t> group = path_groups(files);
  const std::vector<bool> mechanical = join_asset_folders(files, group);
  std::vector<Commit> commits = commits_in(placed_order(files, group), group);
  for (Commit& commit : commits) {
    commit.mechanical = std::ranges::all_of(
        commit.files, [&mechanical](std::uint32_t at) { return mechanical[at]; });
  }
  return commits;
}
}
