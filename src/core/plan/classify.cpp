#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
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
    const bool plain = !files[at].binary && !files[at].link;
    if (!plain && !migration(files[at]) && folder != asset_folders.end()) {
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
}

std::string folder_of(std::string_view path) {
  return std::string(path.substr(0, path.rfind('/') + 1));
}

bool migration(const ChangedFile& file) {
  return ('/' + file.diff.new_path).contains("/migrations/");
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
  return file.code && !file.binary && !file.link && !migration(file) &&
         (named || within.contains("/tests/") || within.contains("/test/"));
}

Wants wants_of(std::span<const ChangedFile> files, const Documents& documents, const Links& links) {
  return Wants{.together = {path_groups(files), asset_groups(files),
                            content_groups(files, documents), links.beside},
               .waits = links.waits};
}

std::vector<std::uint32_t> groups_of(std::span<const std::vector<std::uint32_t>> together,
                                     std::size_t files) {
  std::vector<std::uint32_t> group = index_list(files);
  for (const std::vector<std::uint32_t>& leaders : together) {
    for (const std::uint32_t at : indexes(leaders.size())) {
      unite(group, at, leaders[at]);
    }
  }
  flatten(group);
  return group;
}

std::vector<std::uint32_t> commit_numbers(std::span<const ChangedFile> files, const Wants& wants) {
  return order_detail::ordered(files, wants.waits, groups_of(wants.together, files.size()));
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
