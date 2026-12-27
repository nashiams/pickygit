#pragma once
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "frame/frame.hpp"
namespace pickygit::tui_detail {
constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
struct Pair {
  std::size_t old_line{};
  std::size_t new_line{};
};
struct Item {
  std::string_view sign{};
  Look look{};
  std::vector<Span> spans{};
};
struct Pen {
  Area area{};
  std::size_t row{};
};
struct Part {
  std::string text{};
  Look look{};
};
struct Row {
  std::vector<Part> left{};
  std::vector<Part> right{};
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
std::vector<Pair> pairs(const Hunk& hunk);
Item item(const Hunk& hunk, std::size_t line, std::size_t other);
std::string header(const Hunk& hunk);
void draw(Canvas& canvas, Pen& pen, const Item& shown);
void unified(Canvas& canvas, const Area& area, const FileDiff& file, bool focused);
void side_by_side(Canvas& canvas, const Area& area, const FileDiff& file, bool focused);
std::string position(std::size_t at, std::size_t count);
bool mode_changed(const FileDiff& file);
void status(Canvas& canvas, const Area& area, const State& state);
void plan_list(Canvas& canvas, const Area& area, const State& state);
void file_tree(Canvas& canvas, const Area& area, const State& state);
void real_log(Canvas& canvas, const Area& area, const State& state);
std::size_t note(Canvas& canvas, const Area& area, const State& state);
void popup(Canvas& canvas, const State& state);
}
