#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "tui/tui.hpp"
namespace pickygit::tui_detail {
enum class Look {
  plain,
  muted,
  strong,
  hunk,
  added,
  removed,
  old_word,
  new_word,
  good,
  warn,
  bad,
  chosen
};
struct Span {
  std::string text{};
  Look look{};
};
struct Cell {
  std::string text{" "};
  Look look{};
};
using Line = std::vector<Cell>;
struct Area {
  std::size_t left{};
  std::size_t top{};
  std::size_t width{};
  std::size_t height{};
};
struct Canvas {
  Size size{};
  std::vector<Cell> cells{};
};
std::vector<Line> wrapped(const std::vector<Span>& spans, std::size_t width, std::size_t rows,
                          const Line& start = {});
Canvas blank(Size size);
void put(Canvas& canvas, std::size_t left, std::size_t top, const Line& line);
Area framed(Canvas& canvas, const Area& area, std::string_view title, std::string_view footer = {},
            bool focused = false);
Line lit(Line line, std::size_t width);
Line clipped(const std::vector<Span>& spans, std::size_t width);
std::string text_of(const Canvas& canvas);
std::string looks_of(const Canvas& canvas);
}
