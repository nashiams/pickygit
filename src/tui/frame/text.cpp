#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <ftxui/screen/string.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/diff/utf8.hpp"
#include "frame/frame.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::size_t tab = 4;
struct Range {
  std::uint32_t first{};
  std::uint32_t last{};
};
constexpr std::array hidden{
    Range{0x80, 0x9F},       Range{0xAD, 0xAD},     Range{0x34F, 0x34F},   Range{0x61C, 0x61C},
    Range{0x115F, 0x1160},   Range{0x17B4, 0x17B5}, Range{0x180B, 0x180F}, Range{0x200B, 0x200F},
    Range{0x2028, 0x202E},   Range{0x2060, 0x206F}, Range{0x3164, 0x3164}, Range{0xFE00, 0xFE0E},
    Range{0xFEFF, 0xFEFF},   Range{0xFFA0, 0xFFA0}, Range{0xFFF0, 0xFFFB}, Range{0x1BCA0, 0x1BCA3},
    Range{0xE0000, 0xE0FFF},
};
struct Wrap {
  std::vector<Line> lines{Line{}};
  std::size_t width{};
  std::size_t rows{};
  std::size_t indent{};
  std::size_t column{};
};

std::size_t size_of(char lead) {
  return static_cast<std::size_t>(std::max(1, std::countl_one(static_cast<unsigned char>(lead))));
}

std::uint32_t code_of(std::string_view letter) {
  std::uint32_t code = static_cast<unsigned char>(letter.front()) & (0x7FU >> (letter.size() - 1));
  for (const char next : letter.substr(1)) {
    code = (code << 6U) | (static_cast<unsigned char>(next) & 0x3FU);
  }
  return code;
}

std::string hex(std::uint32_t code) { return std::format("<{:04X}>", code); }

bool push(Wrap& wrap, std::string text, Look look, std::size_t cells) {
  if (wrap.lines.back().size() + cells > wrap.width) {
    if (wrap.lines.size() >= wrap.rows || wrap.indent + cells > wrap.width) {
      return false;
    }
    wrap.lines.emplace_back(wrap.indent);
  }
  wrap.lines.back().push_back({std::move(text), look});
  wrap.lines.back().resize(wrap.lines.back().size() + cells - 1, Cell{"", look});
  wrap.column += cells;
  return true;
}

bool spelled(Wrap& wrap, std::string_view name, Look look) {
  for (const char letter : name) {
    if (!push(wrap, std::string(1, letter), look, 1)) {
      return false;
    }
  }
  return true;
}

bool place(Wrap& wrap, std::string_view letter, Look look) {
  const std::uint32_t code = code_of(letter);
  if (code == '\t') {
    return spelled(wrap, std::string(tab - wrap.column % tab, ' '), look);
  }
  if (std::ranges::any_of(
          hidden, [code](Range range) { return code >= range.first && code <= range.last; })) {
    return spelled(wrap, hex(code), look);
  }
  if (code < 0x20 || code == 0x7F) {
    return spelled(wrap, std::string{'^', static_cast<char>(code ^ 0x40U)}, look);
  }
  const auto cells = static_cast<std::size_t>(ftxui::string_width(letter));
  if (cells > 0) {
    return push(wrap, std::string(letter), look, cells);
  }
  Line& line = wrap.lines.back();
  if (line.size() == wrap.indent) {
    return spelled(wrap, hex(code), look);
  }
  Cell& last = line.back().text.empty() ? line[line.size() - 2] : line.back();
  last.text += letter;
  return true;
}
}

std::vector<Line> wrapped(const std::vector<Span>& spans, std::size_t width, std::size_t rows,
                          const Line& start) {
  if (rows == 0) {
    return {};
  }
  Wrap wrap{.lines = {start}, .width = width, .rows = rows, .indent = start.size()};
  for (const Span& span : spans) {
    const std::string text = escape_non_utf8(span.text);
    for (std::size_t at = 0; at < text.size(); at += size_of(text[at])) {
      if (!place(wrap, std::string_view(text).substr(at, size_of(text[at])), span.look)) {
        return wrap.lines;
      }
    }
  }
  return wrap.lines;
}
}
