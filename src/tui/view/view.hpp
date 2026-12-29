#pragma once
#include <cstddef>
#include <string>
#include <vector>

#include "frame/frame.hpp"
#include "tui/tui.hpp"
namespace pickygit::tui_detail {
struct Row {
  std::vector<Span> left{};
  std::vector<Span> right{};
};
void draw_row(Canvas& canvas, const Area& inner, std::size_t top, const Row& shown, bool chosen);
std::size_t first_shown(std::size_t at, std::size_t count, std::size_t height);
void listed(Canvas& canvas, const Area& inner, std::size_t count, std::size_t at, bool focused,
            const auto& row_of) {
  const std::size_t first = first_shown(at, count, inner.height);
  for (std::size_t line = 0; line < inner.height && first + line < count; ++line) {
    draw_row(canvas, inner, inner.top + line, row_of(first + line), focused && first + line == at);
  }
}
void patch(Canvas& canvas, const Area& area, const State& state, bool beside);
std::string position(std::size_t at, std::size_t count);
void status(Canvas& canvas, const Area& area, const State& state);
void plan_list(Canvas& canvas, const Area& area, const State& state);
void file_tree(Canvas& canvas, const Area& area, const State& state);
void real_log(Canvas& canvas, const Area& area, const State& state);
Canvas drawn(const State& state, Size size);
}
