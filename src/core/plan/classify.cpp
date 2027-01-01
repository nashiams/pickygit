#include <algorithm>
#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/group/group.hpp"
#include "core/order/order.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit::plan_detail {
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

namespace {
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

std::vector<std::uint32_t> turns_of(std::span<const ChangedFile> files, const Groups& groups) {
  std::set<Key> keys;
  for (const std::uint32_t at : indexes(files.size())) {
    const bool migration = place_of(files[at]) == Place::last;
    const std::string& path = files[at].diff.new_path;
    keys.insert(Key{.after_migrations = !migration,
                    .base = migration ? path.substr(folder_of(path).size()) : std::string{},
                    .path = path,
                    .at = at});
  }
  std::vector<bool> listed(groups.of.size());
  std::vector<std::uint32_t> turns;
  for (const Key& key : keys) {
    const std::uint32_t group = groups.of[key.at];
    if (group < files.size() && !listed[group]) {
      listed[group] = true;
      turns.push_back(group);
    }
  }
  return turns;
}

std::vector<Place> group_places(std::span<const ChangedFile> files, const Groups& groups) {
  std::vector<Place> place(groups.of.size(), Place::first);
  for (const std::uint32_t at : indexes(files.size())) {
    if (groups.of[at] < files.size()) {
      place[groups.of[at]] = std::max(place[groups.of[at]], place_of(files[at]));
    }
  }
  return place;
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
  const Links links = links_of(files);
  std::vector<std::uint32_t> group = path_groups(files, links.firm.size());
  join_asset_folders(files, group);
  join_content(files, sample, group);
  Graph waits = order_detail::settled(links, group);
  const Groups groups = groups_of(
      files,
      routes_of(files, links.imported, Units{.of = std::move(group), .waits = std::move(waits)}));
  return order_detail::ranks(files, groups, turns_of(files, groups), group_places(files, groups),
                             order_detail::ties_of(files, groups));
}
}

namespace pickygit {
std::vector<bool> mechanical(std::span<const ChangedFile> files, const Plan& planned) {
  const std::vector<std::optional<std::uint32_t>> assets = plan_detail::assets_of(files);
  std::vector<bool> commits;
  for (const std::vector<Holding>& held : holdings(files, slots_of(files), planned)) {
    commits.push_back(std::ranges::all_of(
        held, [&assets](const Holding& holding) { return assets[holding.file].has_value(); }));
  }
  return commits;
}
}
