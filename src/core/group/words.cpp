#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/group/group.hpp"

namespace pickygit {
namespace {
constexpr std::string_view keyword_list =
    "alignas alignof and and_eq asm assert async auto await bitand bitor bool break case catch "
    "char char16_t char32_t char8_t class co_await co_return co_yield compl concept const "
    "const_cast consteval constexpr constinit continue decltype def default del delete double "
    "dynamic_cast elif else enum except explicit export extern false finally float for friend "
    "from global goto import inline int lambda long match mutable namespace new noexcept none "
    "nonlocal not not_eq nullptr operator or_eq pass private protected public raise register "
    "reinterpret_cast requires return short signed sizeof static static_assert static_cast "
    "struct switch template this thread_local throw true try type typedef typeid typename union "
    "unsigned using virtual void volatile wchar_t while with xor xor_eq yield";
constexpr auto keywords = [] {
  std::array<std::string_view, std::ranges::count(keyword_list, ' ') + 1> found{};
  std::ranges::transform(std::views::split(keyword_list, ' '), found.begin(), [](const auto part) {
    return std::string_view(part.begin(), part.end());
  });
  return found;
}();
constexpr std::size_t shortest_word = 3;
constexpr std::size_t sample_size = 256;
constexpr std::size_t binary_prefix = 8000;
constexpr std::uint64_t largest_sampled_blob = std::uint64_t{1} << 20;
constexpr std::uint64_t sampled_bytes_at_most = std::uint64_t{16} << 20;

char folded(char letter) {
  if (letter >= 'A' && letter <= 'Z') {
    return static_cast<char>(letter - 'A' + 'a');
  }
  const bool kept =
      letter == '_' || (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9');
  return kept ? letter : ' ';
}

void each_word(std::string_view text, const auto& visit) {
  std::string letters = std::string(text) + ' ';
  for (char& letter : letters) {
    letter = folded(letter);
  }
  std::size_t at = 0;
  for (std::size_t end = letters.find(' '); end != std::string::npos; end = letters.find(' ', at)) {
    const std::size_t start = letters.find_first_not_of("0123456789", at);
    if (end - start >= shortest_word) {
      visit(std::string_view(letters).substr(start, end - start));
    }
    at = end + 1;
  }
}

struct Counted {
  std::uint64_t texts{};
  std::uint64_t last{};
};
}

std::vector<std::string> words_in(std::string_view text) {
  std::vector<std::string> words;
  each_word(text, [&words](std::string_view word) {
    if (!std::ranges::binary_search(keywords, word)) {
      words.emplace_back(word);
    }
  });
  std::ranges::sort(words);
  const auto repeated = std::ranges::unique(words);
  words.erase(repeated.begin(), repeated.end());
  return words;
}

std::vector<std::size_t> sample_picks(std::size_t blobs) {
  const std::size_t picks = std::min(blobs, sample_size);
  std::vector<std::size_t> picked;
  for (const std::size_t pick : std::views::iota(std::size_t{}, picks)) {
    picked.push_back(pick * blobs / picks);
  }
  return picked;
}

std::vector<std::size_t> sample_within(std::span<const std::uint64_t> sizes) {
  std::vector<std::size_t> kept;
  std::uint64_t total = 0;
  for (const std::size_t at : std::views::iota(std::size_t{}, sizes.size())) {
    if (sizes[at] > largest_sampled_blob) {
      continue;
    }
    if (total + sizes[at] > sampled_bytes_at_most) {
      break;
    }
    total += sizes[at];
    kept.push_back(at);
  }
  return kept;
}

Documents documents_of(std::span<const std::string> sample,
                       std::span<const std::vector<std::string>> changed) {
  Documents documents;
  std::map<std::string_view, Counted> known;
  for (const std::vector<std::string>& words : changed) {
    if (sample.empty() && !words.empty()) {
      ++documents.count;
    }
    for (const std::string& word : words) {
      Counted& found = known[word];
      if (sample.empty()) {
        ++found.texts;
      }
    }
  }
  for (const std::string& text : sample) {
    if (!std::string_view(text).substr(0, binary_prefix).contains('\0')) {
      ++documents.count;
      each_word(text, [&](std::string_view word) {
        const auto found = known.find(word);
        if (found != known.end()) {
          Counted& counted = found->second;
          if (counted.last != documents.count) {
            ++counted.texts;
          }
          counted.last = documents.count;
        }
      });
    }
  }
  for (const auto& [word, counted] : known) {
    if (counted.texts > 0) {
      documents.holding.emplace(word, counted.texts);
    }
  }
  return documents;
}
}
