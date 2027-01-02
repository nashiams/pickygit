#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct Sample {
  std::vector<std::string> paths{};
  std::vector<std::size_t> picked{};
  std::vector<std::string> texts{};
};
enum class Letters { kept, folded };
struct Documents {
  std::uint64_t count{};
  std::map<std::string, std::uint64_t, std::less<>> holding{};
  bool operator==(const Documents&) const = default;
};
struct Said {
  std::set<std::string> words{};
  std::set<std::string> edits{};
};
inline constexpr std::uint64_t common_above_one_in = 16;
using Weights = std::map<std::string, std::uint64_t, std::less<>>;
constexpr auto in_word = [](char letter) {
  return letter == '_' || (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
         (letter >= '0' && letter <= '9');
};
constexpr auto is_capital = [](char letter) { return letter >= 'A' && letter <= 'Z'; };
std::string folded(std::string_view text);
std::string lines_of(const FileDiff& diff, char sign);
template <typename Letters, typename Visit>
void each_run(std::string_view text, Letters, Visit visit) {
  static constexpr auto table = [] {
    std::array<bool, 256> kept{};
    std::ranges::generate(kept, [at = 0]() mutable { return Letters{}(static_cast<char>(at++)); });
    return kept;
  }();
  constexpr auto inside = [](unsigned char letter) { return table.at(letter); };
  for (auto from = std::ranges::find_if(text, inside); from != text.end();) {
    const auto to = std::find_if_not(from, text.end(), inside);
    visit(std::string_view(from, to));
    from = std::find_if(to, text.end(), inside);
  }
}
using WordSet = std::unordered_set<std::string_view>;
WordSet written_in(std::string_view text);
std::set<std::string> words_in(std::string_view text, std::size_t shortest = 2);
std::vector<std::size_t> sample_picks(std::size_t blobs);
std::vector<std::size_t> sample_within(std::span<const std::uint64_t> sizes);
Documents documents_of(std::span<const std::string_view> texts, std::span<const std::string> asked,
                       Letters letters);
std::uint64_t isqrt(std::uint64_t value);
bool common(const Documents& documents, std::string_view word, std::uint64_t limit);
std::uint64_t idf(std::uint64_t count, std::uint64_t holding);
Weights weights_of(std::string_view path, const Said& said, const Documents& documents);
using Entries = std::map<std::uint32_t, std::uint64_t>;
struct Interned {
  std::vector<Entries> files{};
  std::size_t keys{};
};
Interned interned(std::span<const Weights> files);
std::uint64_t dot_of(const Entries& one, const Entries& other);
std::vector<std::uint32_t> groups_of(std::span<const Weights> files,
                                     std::vector<std::uint32_t> leader);
std::string only_in(const std::set<std::string>& words, const std::set<std::string>& others);
constexpr auto content_file = [](const ChangedFile& file) {
  return !file.binary && !file.link && !file.large && !file.diff.hunks.empty();
};
Documents changed_words(std::span<const ChangedFile> files, std::span<const std::string> sample);
std::vector<std::uint32_t> content_groups(std::span<const ChangedFile> files,
                                          const Documents& documents);
}
