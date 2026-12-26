#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "core/diff/diff.hpp"
#include "frame/frame.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
constexpr Size smallest{60, 16};
constexpr std::size_t side_by_side_from = 120;
constexpr std::array left_tenths{4UZ, 5UZ, 0UZ};

Canvas drawn(const State& state, Size size) {
  Canvas canvas = blank(size);
  if (size.width < smallest.width || size.height < smallest.height) {
    const std::vector<Line> lines =
        wrapped({{"make the window bigger", Look::plain}}, size.width, size.height);
    for (std::size_t row = 0; row < lines.size(); ++row) {
      put(canvas, 0, row, lines[row]);
    }
    return canvas;
  }
  const std::size_t left =
      size.width * left_tenths[static_cast<std::size_t>(std::to_underlying(state.view))] / 10;
  const Area patch{left, 0, size.width - left, size.height};
  const FileDiff nothing{};
  const FileDiff& file = state.open < state.files.size() ? state.files[state.open] : nothing;
  if (state.view == View::full && size.width >= side_by_side_from) {
    side_by_side(canvas, patch, file);
  } else {
    unified(canvas, patch, file);
  }
  return canvas;
}
}
}

std::string render(const State& state, Size size) {
  return tui_detail::text_of(tui_detail::drawn(state, size));
}

std::string looks(const State& state, Size size) {
  return tui_detail::looks_of(tui_detail::drawn(state, size));
}
}
