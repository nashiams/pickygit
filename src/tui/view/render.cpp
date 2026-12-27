#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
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
struct Offer {
  std::string_view label{};
  std::string_view key{};
};
constexpr std::array offers{Offer{"Looks right", "x"}, Offer{"Hunk in the wrong place", "enter"},
                            Offer{"Comment", "c"}, Offer{"All", "?"}};

std::vector<Span> bar(std::span<const Offer> shown) {
  std::vector<Span> spans{};
  for (const Offer& offer : shown) {
    if (!spans.empty()) {
      spans.push_back({" | ", Look::muted});
    }
    spans.push_back({offer.label, Look::plain});
    spans.push_back({": ", Look::plain});
    spans.push_back({offer.key, Look::hunk});
  }
  return spans;
}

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
  const std::size_t body = size.height - 2;
  const std::size_t left =
      size.width * left_tenths[static_cast<std::size_t>(std::to_underlying(state.view))] / 10;
  const Area patch{left, 0, size.width - left, body};
  const FileDiff nothing{};
  const FileDiff& file = state.open < state.files.size() ? state.files[state.open] : nothing;
  if (state.view == View::full && size.width >= side_by_side_from) {
    side_by_side(canvas, patch, file);
  } else {
    unified(canvas, patch, file);
  }
  put(canvas, 0, body, wrapped({{state.message, Look::plain}}, size.width, 1)[0]);
  put(canvas, 0, body + 1, wrapped(bar(offers), size.width, 1)[0]);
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
