#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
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
constexpr std::array popup_offers{Offer{"Execute", "enter"}, Offer{"Close", "esc"}};
constexpr std::size_t status_rows = 6;
constexpr std::size_t least_rows = 2;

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

void sides(Canvas& canvas, const State& state, std::size_t width, std::size_t body) {
  const std::size_t free = body - status_rows;
  const std::size_t log_rows = std::max(free / 5, least_rows);
  const std::size_t file_rows = (free - log_rows) / 3;
  const std::size_t plan_rows = free - log_rows - file_rows;
  status(canvas, {0, 0, width, status_rows}, state);
  file_tree(canvas, {0, status_rows, width, file_rows}, state);
  plan_list(canvas, {0, status_rows + file_rows, width, plan_rows}, state);
  real_log(canvas, {0, status_rows + file_rows + plan_rows, width, log_rows}, state);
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
  if (state.view != View::full) {
    sides(canvas, state, left, body);
  }
  const std::size_t noted = note(canvas, {left, 0, size.width - left, body}, state);
  const Area patch{left, noted, size.width - left, body - noted};
  const FileDiff nothing{};
  const FileDiff& file = state.open < state.files.size() ? state.files[state.open] : nothing;
  const bool focused = state.focus == Panel::patch;
  if (state.view == View::full && size.width >= side_by_side_from) {
    side_by_side(canvas, patch, file, focused);
  } else {
    unified(canvas, patch, file, focused);
  }
  const bool open = !std::holds_alternative<std::monostate>(state.popup);
  put(canvas, 0, body, clipped({{state.message, Look::plain}}, size.width));
  put(canvas, 0, body + 1,
      wrapped(bar(open ? std::span<const Offer>(popup_offers) : std::span<const Offer>(offers)),
              size.width, size.height)[0]);
  popup(canvas, state);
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
