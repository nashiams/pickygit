#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/group/group.hpp"
#include "core/plan/phases.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
constexpr std::size_t window = 8;
constexpr std::size_t rarest = 32;
constexpr double joining_percent = 54.0;
constexpr double fewest_bits = 3.0;

struct Group {
  Entries entries{};
  std::uint64_t files{};
};

struct Pair {
  double value{};
  std::uint32_t first{};
  std::uint32_t second{};
};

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
    std::ranges::copy_if(groups[at].entries | std::views::keys, std::back_inserter(shared),
                         [&holders](std::uint32_t key) { return holders[key] > 1; });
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
  const double bits = std::max(fewest_bits, static_cast<double>(std::bit_width(groups.size())));
  const double least = joining_percent * 65536.0 * 65536.0 / (100.0 * bits);
  std::vector<Pair> pairs;
  for (const auto& [first, second] : proposed) {
    const double value =
        static_cast<double>(dot_of(groups[first].entries, groups[second].entries)) /
        static_cast<double>(groups[first].files * groups[second].files);
    if (value >= least) {
      pairs.push_back(Pair{.value = value, .first = first, .second = second});
    }
  }
  std::ranges::sort(
      pairs, {}, [](const Pair& pair) { return std::tuple{-pair.value, pair.first, pair.second}; });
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

Said said_in(const ChangedFile& file, std::size_t shortest = 3) {
  Said said;
  const auto beside = [](auto& one, auto& two) { return (one[0] == ' ') == (two[0] == ' '); };
  for (const Hunk& hunk : file.diff.hunks) {
    for (const auto run : hunk.lines | std::views::chunk_by(beside)) {
      std::map<std::string, std::string> sides;
      for (const std::string& line : run) {
        sides[line.substr(0, 1)] += line;
      }
      const std::set<std::string> gone = words_in(file.whole ? "" : sides["-"], shortest);
      const std::set<std::string> come = words_in(sides["+"], shortest);
      said.words.insert(gone.begin(), gone.end());
      said.words.insert(come.begin(), come.end());
      said.edits.insert(only_in(gone, come) + only_in(come, gone));
    }
  }
  said.edits.erase("~~");
  return said;
}
}

Interned interned(std::span<const Weights> files) {
  std::vector<std::string_view> keys;
  for (const auto& entry : files | std::views::join) {
    keys.emplace_back(entry.first);
  }
  sort_once(keys);
  Interned found{.files = {}, .keys = keys.size()};
  for (const Weights& file : files) {
    Entries& entries = found.files.emplace_back();
    for (const auto& [word, value] : file) {
      const auto key = std::ranges::lower_bound(keys, std::string_view(word));
      entries[static_cast<std::uint32_t>(key - keys.begin())] = value;
    }
  }
  return found;
}

std::uint64_t dot_of(const Entries& one, const Entries& other) {
  std::uint64_t sum = 0;
  for (const auto& [key, value] : one) {
    const auto match = other.find(key);
    if (match != other.end()) {
      sum += value * match->second;
    }
  }
  return sum;
}

std::vector<std::uint32_t> groups_of(std::span<const Weights> files,
                                     std::vector<std::uint32_t> leader) {
  const Interned found = interned(files);
  std::vector<Group> groups(files.size());
  std::vector<std::uint32_t> live = plan_detail::index_list(files.size());
  for (const std::uint32_t at : live) {
    Group& unit = groups[leader[at]];
    ++unit.files;
    for (const auto& [key, value] : found.files[at]) {
      unit.entries[key] += value;
    }
  }
  const auto rounds = 2 * static_cast<std::size_t>(std::bit_width(files.size()));
  for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, rounds)) {
    live = merged(groups, leader, live, scored(groups, live, found.keys));
  }
  plan_detail::flatten(leader);
  return leader;
}

std::string only_in(const std::set<std::string>& words, const std::set<std::string>& others) {
  std::string only = "~";
  for (const std::string& word : words) {
    only += others.contains(word) ? "" : " " + word;
  }
  return only;
}

Documents changed_words(std::span<const ChangedFile> files, std::span<const std::string> sample) {
  Documents changed;
  for (const ChangedFile& file : files | std::views::filter(content_file)) {
    const Said said = said_in(file, 2);
    changed.count += std::ranges::any_of(said.words, [](auto& word) { return word.size() >= 3; });
    for (const std::string& word : said.words) {
      ++changed.holding[word];
    }
  }
  const auto words = changed.holding | std::views::keys;
  return sample.empty()
             ? changed
             : documents_of(std::vector<std::string_view>(sample.begin(), sample.end()),
                            std::vector<std::string>(words.begin(), words.end()), Letters::folded);
}

std::vector<std::uint32_t> content_groups(std::span<const ChangedFile> files,
                                          const Documents& documents) {
  std::vector<std::uint32_t> changed;
  std::ranges::copy_if(plan_detail::indexes(files.size()), std::back_inserter(changed),
                       [&files](std::uint32_t at) { return content_file(files[at]); });
  std::ranges::stable_sort(changed, {}, [&files](std::uint32_t at) -> const std::string& {
    return files[at].diff.new_path;
  });
  std::vector<Weights> weights;
  std::vector<std::uint32_t> group = plan_detail::test_groups(files);
  std::map<std::uint32_t, std::uint32_t> first;
  std::vector<std::uint32_t> leaders;
  for (const std::uint32_t at : changed) {
    const auto next = static_cast<std::uint32_t>(leaders.size());
    leaders.push_back(first.try_emplace(group[at], next).first->second);
    Said said = said_in(files[at]);
    std::erase_if(said.words, [&documents](const std::string& word) {
      return common(documents, word, documents.count / common_above_one_in);
    });
    weights.push_back(weights_of(files[at].diff.new_path, said, documents));
  }
  leaders = groups_of(weights, std::move(leaders));
  for (const std::size_t at : std::views::iota(std::size_t{}, changed.size())) {
    group[changed[at]] = changed[leaders[at]];
  }
  return group;
}
}
