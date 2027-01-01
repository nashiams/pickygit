#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

bool in_word(char letter) {
  return letter == '_' || (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
         (letter >= '0' && letter <= '9');
}

void sort_once(std::vector<std::string_view>& words) {
  std::ranges::sort(words);
  const auto repeated = std::ranges::unique(words);
  words.erase(repeated.begin(), repeated.end());
}
}

std::string folded(std::string_view text) {
  std::string lower(text);
  std::ranges::transform(lower, lower.begin(), [](char letter) {
    return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
  });
  return lower;
}

std::vector<std::string_view> written_in(std::string_view text) {
  std::vector<std::string_view> words;
  for (const auto run : text | std::views::chunk_by([](char one, char next) {
                          return in_word(one) == in_word(next);
                        })) {
    const std::string_view word(run.begin(), run.end());
    const std::size_t digits = word.find_first_not_of("0123456789");
    if (in_word(word.front()) && digits != std::string_view::npos) {
      words.push_back(word.substr(digits));
    }
  }
  return words;
}

std::vector<std::string> words_in(std::string_view text) {
  const std::string lower = folded(text);
  std::vector<std::string_view> words = written_in(lower);
  std::erase_if(words, [](std::string_view word) {
    return word.size() < shortest_word || std::ranges::binary_search(keywords, word);
  });
  sort_once(words);
  return std::vector<std::string>(words.begin(), words.end());
}

std::vector<std::size_t> sample_picks(std::size_t blobs) {
  std::vector<std::size_t> picked(std::min(blobs, sample_size));
  for (std::size_t at = 0; at < picked.size(); ++at) {
    picked[at] = at * blobs / picked.size();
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

Documents documents_of(std::span<const std::string_view> texts, std::span<const std::string> asked,
                       Letters letters) {
  Documents documents;
  for (const std::string& word : asked) {
    documents.holding.try_emplace(word);
  }
  for (const std::string_view text : texts) {
    if (!text.substr(0, binary_prefix).contains('\0')) {
      ++documents.count;
      const std::string shown = letters == Letters::folded ? folded(text) : std::string(text);
      std::vector<std::string_view> words = written_in(shown);
      sort_once(words);
      for (const std::string_view word : words) {
        const auto found = documents.holding.find(word);
        if (found != documents.holding.end()) {
          ++found->second;
        }
      }
    }
  }
  std::erase_if(documents.holding, [](const auto& entry) { return entry.second == 0; });
  return documents;
}
}
