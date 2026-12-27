#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "frame/frame.hpp"
#include "view/view.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::string_view signs = " +-\\";
constexpr std::array sign_looks{Look::plain, Look::added, Look::removed, Look::muted};
constexpr std::string_view separators = " \t\r()[]{}<>,.;:=+-*&|!?~^%#@$'\"/\\";
struct Cut {
  std::size_t head{};
  std::size_t tail{};
};

bool word(char letter) { return !separators.contains(letter); }

std::vector<std::string_view> tokens(std::string_view text) {
  std::vector<std::string_view> out{};
  for (const auto token :
       text | std::views::chunk_by([](char one, char two) { return word(one) && word(two); })) {
    out.emplace_back(token.begin(), token.end());
  }
  return out;
}

std::size_t length(std::span<const std::string_view> words) {
  std::size_t total = 0;
  for (const std::string_view token : words) {
    total += token.size();
  }
  return total;
}

Cut common(std::string_view one, std::string_view two) {
  const std::vector<std::string_view> old_words = tokens(one);
  const std::vector<std::string_view> new_words = tokens(two);
  const auto head = std::ranges::mismatch(old_words, new_words);
  const auto tail =
      std::ranges::mismatch(std::ranges::subrange(head.in1, old_words.end()) | std::views::reverse,
                            std::ranges::subrange(head.in2, new_words.end()) | std::views::reverse);
  return {length(std::span(old_words.begin(), head.in1)),
          length(std::span(tail.in1.base(), old_words.end()))};
}

std::vector<Span> words(std::string_view text, std::string_view other, Look base, Look changed) {
  const Cut cut = common(text, other);
  if (cut.head == 0 && cut.tail == 0) {
    return {{text, base}};
  }
  return {{text.substr(0, cut.head), base},
          {text.substr(cut.head, text.size() - cut.head - cut.tail), changed},
          {text.substr(text.size() - cut.tail), base}};
}
}

std::vector<Pair> pairs(const Hunk& hunk) {
  std::vector<Pair> out{};
  std::size_t open = 0;
  char previous = ' ';
  for (std::size_t at = 0; const std::string& line : hunk.lines) {
    const char sign = line.front();
    const char side = sign == '\\' ? previous : sign;
    previous = side;
    const bool joins =
        open < out.size() &&
        (sign == '\\' ? side == '+' : sign == '+' && hunk.lines[out[open].old_line].front() == '-');
    if (joins) {
      out[open].new_line = at;
      ++open;
    } else {
      out.push_back({side == '+' ? none : at, side == '-' ? none : at});
      if (side != '-') {
        open = out.size();
      }
    }
    ++at;
  }
  return out;
}

Item item(const Hunk& hunk, std::size_t line, std::size_t other) {
  if (line == none) {
    return {};
  }
  const std::string_view text = hunk.lines[line];
  const Look look = sign_looks[signs.find(text.front())];
  if (other == none) {
    return {text.substr(0, 1), look, {{text.substr(1), look}}};
  }
  const Look changed = look == Look::added ? Look::new_word : Look::old_word;
  return {text.substr(0, 1), look,
          words(text.substr(1), std::string_view(hunk.lines[other]).substr(1), look, changed)};
}

bool mode_changed(const FileDiff& file) {
  return !file.old_mode.empty() && !file.new_mode.empty() && file.old_mode != file.new_mode;
}

std::string header(const Hunk& hunk) {
  return std::format("@@ -{},{} +{},{} @@", hunk.old_start, hunk.old_count, hunk.new_start,
                     hunk.new_count);
}
}
