#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <numeric>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/group/group.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
using plan_detail::indexes;
constexpr std::size_t window = 8;
constexpr std::size_t rarest = 32;
constexpr double threshold = 0.18 * 65536.0 * 65536.0;
constexpr std::uint64_t common_above_one_in = 16;

struct Group {
  std::map<std::uint32_t, std::uint64_t> entries{};
  std::uint64_t files{};
};

struct Interned {
  std::vector<Group> groups{};
  std::size_t keys{};
};

struct Pair {
  double value{};
  std::uint32_t first{};
  std::uint32_t second{};
};

Interned interned(std::span<const Weights> files) {
  std::vector<std::string_view> keys;
  for (const Weights& file : files) {
    for (const Weight& weight : file) {
      keys.emplace_back(weight.key);
    }
  }
  std::ranges::sort(keys);
  std::vector<Group> groups;
  for (const Weights& file : files) {
    Group& group = groups.emplace_back(Group{.entries = {}, .files = 1});
    for (const Weight& weight : file) {
      const auto key = std::ranges::lower_bound(keys, std::string_view(weight.key));
      group.entries[static_cast<std::uint32_t>(key - keys.begin())] += weight.value;
    }
  }
  return Interned{.groups = std::move(groups), .keys = keys.size()};
}

std::uint64_t dot(const Group& one, const Group& other) {
  std::uint64_t sum = 0;
  for (const auto& [key, value] : one.entries) {
    const auto [first, last] = other.entries.equal_range(key);
    for (const auto& match : std::ranges::subrange(first, last)) {
      sum += value * match.second;
    }
  }
  return sum;
}

std::vector<std::vector<std::uint32_t>> postings_of(const std::vector<Group>& groups,
                                                    std::span<const std::uint32_t> live,
                                                    std::size_t keys) {
  std::vector<std::uint32_t> holders(keys);
  for (const std::uint32_t at : live) {
    for (const auto& entry : groups[at].entries) {
      ++holders[entry.first];
    }
  }
  std::vector<std::vector<std::uint32_t>> postings(keys);
  for (const std::uint32_t at : live) {
    std::vector<std::uint32_t> shared;
    for (const auto& entry : groups[at].entries) {
      if (holders[entry.first] > 1) {
        shared.push_back(entry.first);
      }
    }
    std::ranges::sort(shared, {},
                      [&holders](std::uint32_t key) { return std::pair{holders[key], key}; });
    shared.resize(std::min(shared.size(), rarest));
    for (const std::uint32_t key : shared) {
      postings[key].push_back(at);
    }
  }
  return postings;
}

std::vector<Pair> scored(const std::vector<Group>& groups, std::span<const std::uint32_t> live,
                         std::size_t keys) {
  std::set<std::pair<std::uint32_t, std::uint32_t>> proposed;
  for (const std::vector<std::uint32_t>& posting : postings_of(groups, live, keys)) {
    for (const std::size_t at : std::views::iota(std::size_t{}, posting.size())) {
      for (const std::uint32_t next :
           posting | std::views::drop(at + 1) | std::views::take(window)) {
        proposed.emplace(posting[at], next);
      }
    }
  }
  std::vector<Pair> pairs;
  for (const auto& [first, second] : proposed) {
    const double value = static_cast<double>(dot(groups[first], groups[second])) /
                         static_cast<double>(groups[first].files * groups[second].files);
    if (value >= threshold) {
      pairs.push_back(Pair{.value = value, .first = first, .second = second});
    }
  }
  std::ranges::sort(pairs, [](const Pair& one, const Pair& other) {
    return std::tuple{other.value, one.first, one.second} <
           std::tuple{one.value, other.first, other.second};
  });
  return pairs;
}

std::vector<std::uint32_t> merged(std::vector<Group>& groups, std::span<std::uint32_t> leader,
                                  std::span<const std::uint32_t> live,
                                  std::span<const Pair> pairs) {
  std::vector<bool> paired(groups.size());
  std::vector<bool> busy(groups.size());
  for (const Pair& pair : pairs) {
    paired[pair.first] = true;
    paired[pair.second] = true;
  }
  for (const Pair& pair : pairs) {
    if (!busy[pair.first] && !busy[pair.second]) {
      busy[pair.first] = true;
      busy[pair.second] = true;
      for (const auto& [key, value] : groups[pair.second].entries) {
        groups[pair.first].entries[key] += value;
      }
      groups[pair.first].files += groups[pair.second].files;
      leader[pair.second] = pair.first;
    }
  }
  std::vector<std::uint32_t> left;
  std::ranges::copy_if(live, std::back_inserter(left),
                       [&](std::uint32_t at) { return paired[at] && leader[at] == at; });
  return left;
}

std::vector<std::string> changed_words(const FileDiff& diff) {
  std::string text;
  for (const Hunk& hunk : diff.hunks) {
    for (const std::string& line : hunk.lines) {
      if (line.starts_with('+') || line.starts_with('-')) {
        text += line;
      }
    }
  }
  return words_in(text);
}

bool common(const Documents& documents, const std::string& word) {
  const auto found = documents.holding.find(word);
  return documents.count / common_above_one_in >= 2 && found != documents.holding.end() &&
         found->second * common_above_one_in > documents.count;
}
}

std::vector<std::uint32_t> groups_of(std::span<const Weights> files) {
  Interned found = interned(files);
  std::vector<std::uint32_t> leader(files.size());
  std::iota(leader.begin(), leader.end(), std::uint32_t{});
  std::vector<std::uint32_t> live = leader;
  const auto rounds = 2 * static_cast<std::size_t>(std::bit_width(files.size()));
  for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, rounds)) {
    live = merged(found.groups, leader, live, scored(found.groups, live, found.keys));
  }
  for (std::uint32_t& at : leader) {
    at = leader[at];
  }
  return leader;
}

bool content_file(const ChangedFile& file) {
  return !file.binary && !file.link && !file.diff.hunks.empty();
}

std::vector<std::uint32_t> content_groups(std::span<const ChangedFile> files,
                                          std::span<const std::string> sample) {
  std::vector<std::uint32_t> changed;
  for (const std::uint32_t at : indexes(files.size())) {
    if (content_file(files[at])) {
      changed.push_back(at);
    }
  }
  std::ranges::stable_sort(changed, {}, [&files](std::uint32_t at) -> const std::string& {
    return files[at].diff.new_path;
  });
  std::vector<std::vector<std::string>> words;
  for (const std::uint32_t at : changed) {
    words.push_back(changed_words(files[at].diff));
  }
  const Documents documents = documents_of(sample, words);
  for (std::vector<std::string>& list : words) {
    std::erase_if(list, [&documents](const std::string& word) { return common(documents, word); });
  }
  std::vector<Weights> weights;
  for (const std::size_t at : std::views::iota(std::size_t{}, changed.size())) {
    weights.push_back(weights_of(files[changed[at]].diff.new_path, words[at], documents));
  }
  std::vector<std::uint32_t> group(files.size());
  std::iota(group.begin(), group.end(), std::uint32_t{});
  const std::vector<std::uint32_t> leaders = groups_of(weights);
  for (const std::size_t at : std::views::iota(std::size_t{}, changed.size())) {
    group[changed[at]] = changed[leaders[at]];
  }
  return group;
}
}
