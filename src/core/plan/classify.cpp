#include <algorithm>
#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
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
std::vector<std::uint32_t> asset_groups(std::span<const ChangedFile> files) {
  std::vector<std::uint32_t> group;
  for (const std::optional<std::uint32_t>& asset : assets_of(files)) {
    group.push_back(asset.value_or(static_cast<std::uint32_t>(group.size())));
  }
  return group;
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

std::vector<std::uint32_t> nearest_from_end(const Graph& next, std::uint32_t files) {
  std::vector<std::uint32_t> found(next.size());
  std::uint32_t commit{};
  for (const std::uint32_t node : order_detail::finish_order(next) | std::views::reverse) {
    commit = node < files ? files - 1 - node : commit;
    found[node] = commit;
  }
  return found;
}

std::vector<std::uint32_t> beside_imports(const Links& links, std::span<const std::uint32_t> group,
                                          std::span<const std::uint32_t> rank,
                                          std::uint32_t files) {
  Graph needs(group.size());
  Graph users(group.size());
  for (const std::span<const std::vector<std::uint32_t>> waits :
       {std::span(links.firm), std::span(links.yields)}) {
    for (const std::uint32_t from : indexes(waits.size())) {
      for (const std::uint32_t to : waits[from]) {
        const std::uint32_t user = group[from];
        const std::uint32_t used = group[to];
        if (used >= files) {
          needs[user < files ? rank[user] : user].push_back(used);
        }
        if (user >= files) {
          users[used < files ? files - 1 - rank[used] : used].push_back(user);
        }
      }
    }
  }
  const std::vector<std::uint32_t> after_first = nearest_from_end(needs, files);
  const std::vector<std::uint32_t> last = nearest_from_end(users, files);
  std::vector<std::uint32_t> numbers;
  for (const std::uint32_t node : group.first(files)) {
    numbers.push_back(
        node < files ? rank[node]
                     : std::max(rank[node], std::min(files - 1 - after_first[node], last[node])));
  }
  return numbers;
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

bool is_test(const ChangedFile& file) {
  const std::string& path = file.diff.new_path;
  const std::string base = path.substr(folder_of(path).size());
  const std::string within = '/' + path;
  const bool named =
      file.language
          .transform([&base](const Language& language) {
            return std::ranges::any_of(language.tests, [&base](const TestName& name) {
              return base.starts_with(name.prefix) && base.ends_with(name.suffix);
            });
          })
          .value_or(false);
  return place_of(file) == Place::middle &&
         (named || within.contains("/tests/") || within.contains("/test/"));
}

Wants wants_of(std::span<const ChangedFile> files, const Documents& documents, const Links& links) {
  return Wants{
      .together = {path_groups(files), asset_groups(files), content_groups(files, documents)},
      .links = links};
}

std::vector<std::uint32_t> commit_numbers(std::span<const ChangedFile> files, const Wants& wants) {
  const Groups groups = groups_of(files, wants);
  const std::vector<std::uint32_t> rank =
      order_detail::ranks(files, groups, turns_of(files, groups), group_places(files, groups),
                          order_detail::ties_of(files, groups));
  return beside_imports(wants.links, groups.of, rank, static_cast<std::uint32_t>(files.size()));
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
