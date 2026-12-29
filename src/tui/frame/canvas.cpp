#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "frame/frame.hpp"
namespace pickygit::tui_detail {
namespace {
constexpr std::string_view letters = " msharRAgwbc";

Line border(std::string_view left, std::string_view right, std::size_t inside, Look look) {
  Line line(inside + 2, Cell{"─", look});
  line.front().text = left;
  line.back().text = right;
  return line;
}

std::string joined(const Canvas& canvas, const auto& shown) {
  std::vector<std::string> rows(canvas.size.height);
  for (std::size_t at = 0; at < canvas.cells.size(); ++at) {
    rows[at / canvas.size.width] += shown(canvas.cells[at]);
  }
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
  for (const std::size_t edge : {start, start + line.size()}) {
    if (edge < canvas.cells.size() && canvas.cells[edge].text.empty()) {
      canvas.cells[edge - 1].text = " ";
      canvas.cells[edge].text = " ";
    }
  }
  std::ranges::copy(line, canvas.cells.begin() + static_cast<std::ptrdiff_t>(start));
}

Area framed(Canvas& canvas, const Area& area, std::string_view title, std::string_view footer,
            bool focused) {
  const Look look = focused ? Look::good : Look::muted;
  const Area inner{area.left + 1, area.top + 1, area.width - 2, area.height - 2};
  const std::size_t bottom = inner.top + inner.height;
  put(canvas, area.left, area.top, border("╭", "╮", inner.width, look));
  put(canvas, area.left, bottom, border("╰", "╯", inner.width, look));
  for (std::size_t top = inner.top; top < bottom; ++top) {
    put(canvas, area.left, top, {{"│", look}});
    put(canvas, inner.left + inner.width, top, {{"│", look}});
  }
  put(canvas, area.left + 2, area.top,
      clipped({{std::string(title), Look::plain}}, inner.width - 1));
  const Line end = clipped({{std::string(footer), look}}, inner.width);
  put(canvas, inner.left + inner.width - 1 - end.size(), bottom, end);
  return inner;
}

Line lit(Line line, std::size_t width) {
  line.resize(width);
  for (Cell& cell : line) {
    cell.look = Look::chosen;
  }
  return line;
}

Line clipped(const std::vector<Span>& spans, std::size_t width) {
  const auto rows_in = [&spans](std::size_t cells) { return wrapped(spans, cells, 2); };
  const std::vector<Line> whole = rows_in(width);
  if (whole.size() != 2) {
    return whole[0];
  }
  Line cut = rows_in(width - 1)[0];
  cut.push_back({"…", cut.back().look});
  return cut;
}

std::string text_of(const Canvas& canvas) {
  return joined(canvas, [](const Cell& cell) -> const std::string& { return cell.text; });
}

std::string looks_of(const Canvas& canvas) {
  return joined(canvas, [](const Cell& cell) {
    return letters[static_cast<std::size_t>(std::to_underlying(cell.look))];
  });
}
}
