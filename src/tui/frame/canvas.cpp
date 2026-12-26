#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "frame/frame.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::string_view letters = " msharRA";

Line border(std::string_view left, std::string_view right, std::size_t inside) {
  Line line(inside + 2, Cell{"─", Look::muted});
  line.front().text = left;
  line.back().text = right;
  return line;
}

Line ascii(std::string_view text, Look look) {
  Line line{};
  for (const char letter : text) {
    line.push_back({std::string(1, letter), look});
  }
  return line;
}

std::string joined(const std::vector<std::string>& rows) {
  std::string out{};
  for (const std::string& row : rows) {
    out += row.substr(0, row.find_last_not_of(' ') + 1);
    out += '\n';
  }
  return out;
}
}

Canvas blank(Size size) { return {size, std::vector<Cell>(size.width * size.height)}; }

void put(Canvas& canvas, std::size_t left, std::size_t top, const Line& line) {
  const std::size_t start = top * canvas.size.width + left;
  std::ranges::copy(line, canvas.cells.begin() + static_cast<std::ptrdiff_t>(start));
}

Area framed(Canvas& canvas, const Area& area, std::string_view title) {
  const Area inner{area.left + 1, area.top + 1, area.width - 2, area.height - 2};
  put(canvas, area.left, area.top, border("╭", "╮", inner.width));
  put(canvas, area.left, inner.top + inner.height, border("╰", "╯", inner.width));
  for (std::size_t top = inner.top; top < inner.top + inner.height; ++top) {
    put(canvas, area.left, top, {{"│", Look::muted}});
    put(canvas, inner.left + inner.width, top, {{"│", Look::muted}});
  }
  put(canvas, area.left + 2, area.top, ascii(title, Look::plain));
  return inner;
}

std::string text_of(const Canvas& canvas) {
  std::vector<std::string> rows(canvas.size.height);
  for (std::size_t at = 0; at < canvas.cells.size(); ++at) {
    rows[at / canvas.size.width] += canvas.cells[at].text;
  }
  return joined(rows);
}

std::string looks_of(const Canvas& canvas) {
  std::vector<std::string> rows(canvas.size.height);
  for (std::size_t at = 0; at < canvas.cells.size(); ++at) {
    rows[at / canvas.size.width] +=
        letters[static_cast<std::size_t>(std::to_underlying(canvas.cells[at].look))];
  }
  return joined(rows);
}
}
