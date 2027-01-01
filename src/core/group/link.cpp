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
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
constexpr std::size_t window = 8;
constexpr std::size_t rarest = 32;
constexpr double joining_percent = 54.0;
constexpr double fewest_bits = 3.0;
constexpr std::uint64_t common_above_one_in = 16;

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

std::string only_in(const std::vector<std::string>& words, const std::vector<std::string>& others) {
  std::string only = "~";
  for (const std::string& word : words) {
    only += std::ranges::binary_search(others, word) ? "" : " " + word;
  }
  return only;
}

Said said_in(const ChangedFile& file) {
  Said said;
  for (const Hunk& hunk : file.diff.hunks) {
    for (const auto run : hunk.lines | std::views::chunk_by([](const auto& one, const auto& next) {
                            return one.starts_with(' ') == next.starts_with(' ');
                          })) {
      std::map<std::string, std::string> sides;
      for (const std::string& line : run) {
        sides[line.substr(0, 1)] += line;
      }
      const std::vector<std::string> gone = words_in(file.whole ? "" : sides["-"]);
      const std::vector<std::string> come = words_in(sides["+"]);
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
  for (const Weights& file : files) {
    for (const auto& entry : file) {
      keys.emplace_back(entry.first);
    }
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

std::vector<std::uint32_t> groups_of(std::span<const Weights> files) {
  Interned found = interned(files);
  std::vector<Group> groups;
  for (Entries& entries : found.files) {
    groups.push_back(Group{.entries = std::move(entries), .files = 1});
  }
  std::vector<std::uint32_t> leader = plan_detail::index_list(files.size());
  std::vector<std::uint32_t> live = leader;
  const auto rounds = 2 * static_cast<std::size_t>(std::bit_width(files.size()));
  for ([[maybe_unused]] const std::size_t step : std::views::iota(std::size_t{}, rounds)) {
    live = merged(groups, leader, live, scored(groups, live, found.keys));
  }
  plan_detail::flatten(leader);
  return leader;
}

bool content_file(const ChangedFile& file) {
  return !file.binary && !file.link && !file.diff.hunks.empty();
}

Documents changed_words(std::span<const ChangedFile> files, std::span<const std::string> sample) {
  Documents changed;
  for (const ChangedFile& file : files | std::views::filter(content_file)) {
    const Said said = said_in(file);
    changed.count += said.words.empty() ? 0U : 1U;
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
  for (const std::uint32_t at : changed) {
    Said said = said_in(files[at]);
    std::erase_if(said.words, [&documents](const std::string& word) {
      return common(documents, word, documents.count / common_above_one_in);
    });
    weights.push_back(weights_of(files[at].diff.new_path, said, documents));
  }
  std::vector<std::uint32_t> group = plan_detail::index_list(files.size());
  const std::vector<std::uint32_t> leaders = groups_of(weights);
  for (const std::size_t at : std::views::iota(std::size_t{}, changed.size())) {
    group[changed[at]] = changed[leaders[at]];
  }
  return group;
}
}
